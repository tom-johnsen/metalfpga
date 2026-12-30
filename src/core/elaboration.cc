#include "core/elaboration.hh"

#include "core/lowering.hh"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <queue>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace gpga {

namespace {

const Module* FindModule(const Program& program, const std::string& name) {
  for (const auto& module : program.modules) {
    if (module.name == name) {
      return &module;
    }
  }
  return nullptr;
}

const Net* FindNet(const Module& module, const std::string& name) {
  for (const auto& net : module.nets) {
    if (net.name == name) {
      return &net;
    }
  }
  return nullptr;
}

const Port* FindPort(const Module& module, const std::string& name) {
  for (const auto& port : module.ports) {
    if (port.name == name) {
      return &port;
    }
  }
  return nullptr;
}

const Function* FindFunction(const Module& module, const std::string& name) {
  for (const auto& func : module.functions) {
    if (func.name == name) {
      return &func;
    }
  }
  return nullptr;
}

Instance CloneInstance(const Instance& instance) {
  Instance out;
  out.module_name = instance.module_name;
  out.name = instance.name;
  out.has_array = instance.has_array;
  if (instance.array_msb) {
    out.array_msb = CloneExpr(*instance.array_msb);
  }
  if (instance.array_lsb) {
    out.array_lsb = CloneExpr(*instance.array_lsb);
  }
  for (const auto& override_item : instance.param_overrides) {
    ParamOverride param;
    param.name = override_item.name;
    if (override_item.expr) {
      param.expr = CloneExpr(*override_item.expr);
    }
    out.param_overrides.push_back(std::move(param));
  }
  for (const auto& conn : instance.connections) {
    Connection connection;
    connection.port = conn.port;
    if (conn.expr) {
      connection.expr = CloneExpr(*conn.expr);
    }
    out.connections.push_back(std::move(connection));
  }
  return out;
}

bool MatchDefparamInstance(const std::string& instance,
                           const std::string& instance_name,
                           std::string* tail) {
  if (tail) {
    tail->clear();
  }
  if (instance.empty()) {
    return false;
  }
  std::vector<std::string> parts;
  size_t start = 0;
  while (start < instance.size()) {
    size_t next = instance.find('.', start);
    if (next == std::string::npos) {
      parts.push_back(instance.substr(start));
      break;
    }
    parts.push_back(instance.substr(start, next - start));
    start = next + 1;
  }
  if (parts.empty()) {
    return false;
  }
  std::string flat = parts[0];
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i > 0) {
      flat += "__";
      flat += parts[i];
    }
    if (flat == instance_name) {
      if (tail && i + 1 < parts.size()) {
        std::string suffix;
        for (size_t j = i + 1; j < parts.size(); ++j) {
          if (!suffix.empty()) {
            suffix += ".";
          }
          suffix += parts[j];
        }
        *tail = suffix;
      }
      return true;
    }
  }
  return false;
}

bool ProgramHasModuleNamed(const Program& program, const std::string& name) {
  for (const auto& module : program.modules) {
    if (module.name == name) {
      return true;
    }
  }
  return false;
}

std::string DefparamHead(const std::string& instance) {
  if (instance.empty()) {
    return {};
  }
  size_t dot = instance.find('.');
  if (dot == std::string::npos) {
    return instance;
  }
  return instance.substr(0, dot);
}

std::unordered_set<std::string> GenerateLabelCandidates(
    const std::unordered_set<std::string>& instance_names) {
  std::unordered_set<std::string> labels;
  for (const auto& name : instance_names) {
    size_t split = name.find("__");
    if (split == std::string::npos) {
      continue;
    }
    std::string head = name.substr(0, split);
    if (instance_names.count(head) == 0) {
      labels.insert(std::move(head));
    }
  }
  return labels;
}

bool ValidateDefparamAmbiguity(
    const Program& program,
    const std::vector<DefParam>& defparams,
    const std::unordered_set<std::string>& instance_names,
    const std::unordered_set<std::string>& generate_label_names,
    Diagnostics* diagnostics) {
  std::unordered_set<std::string> generate_labels =
      GenerateLabelCandidates(instance_names);
  generate_labels.insert(generate_label_names.begin(),
                         generate_label_names.end());
  auto has_generate_segment = [&](const std::string& head) -> bool {
    if (head.empty()) {
      return false;
    }
    std::string prefix = head + "__";
    for (const auto& name : instance_names) {
      if (name.rfind(prefix, 0) == 0) {
        return true;
      }
      size_t start = 0;
      while (start < name.size()) {
        size_t next = name.find("__", start);
        std::string segment =
            (next == std::string::npos) ? name.substr(start)
                                        : name.substr(start, next - start);
        if (segment == head) {
          return true;
        }
        if (next == std::string::npos) {
          break;
        }
        start = next + 2;
      }
    }
    return false;
  };
  for (const auto& defparam : defparams) {
    if (!defparam.instance.empty()) {
      std::string head = DefparamHead(defparam.instance);
      if (!head.empty() &&
          (generate_labels.count(head) != 0 || has_generate_segment(head)) &&
          ProgramHasModuleNamed(program, head)) {
        diagnostics->Add(
            Severity::kError,
            "defparam hierarchical name '" + defparam.instance +
                "' resolves to both module and generate scopes");
        return false;
      }
    }
  }
  return true;
}

bool ValidateDefparamsForModule(
    const Program& program,
    const std::vector<DefParam>& defparams,
    const std::unordered_set<std::string>& instance_names,
    const std::unordered_set<std::string>& generate_label_names,
    Diagnostics* diagnostics) {
  if (!ValidateDefparamAmbiguity(program, defparams, instance_names,
                                 generate_label_names, diagnostics)) {
    return false;
  }
  for (const auto& defparam : defparams) {
    bool matched = false;
    for (const auto& instance_name : instance_names) {
      if (MatchDefparamInstance(defparam.instance, instance_name, nullptr)) {
        std::string head = DefparamHead(defparam.instance);
        size_t split = instance_name.find("__");
        if (!head.empty() && split != std::string::npos) {
          std::string gen_prefix = instance_name.substr(0, split);
          if (gen_prefix == head &&
              ProgramHasModuleNamed(program, gen_prefix)) {
            diagnostics->Add(
                Severity::kError,
                "defparam hierarchical name '" + defparam.instance +
                    "' resolves to both module and generate scopes");
            return false;
          }
        }
        matched = true;
        break;
      }
    }
    if (!matched) {
      diagnostics->Add(Severity::kError,
                       "unknown instance '" + defparam.instance +
                           "' in defparam");
      return false;
    }
  }
  return true;
}

bool ValidateDefparamsForProgram(const Program& program,
                                 Diagnostics* diagnostics) {
  for (const auto& module : program.modules) {
    std::unordered_set<std::string> instance_names;
    instance_names.reserve(module.instances.size());
    for (const auto& instance : module.instances) {
      instance_names.insert(instance.name);
    }
    if (!ValidateDefparamAmbiguity(program, module.defparams, instance_names,
                                   module.generate_labels, diagnostics)) {
      return false;
    }
  }
  return true;
}

bool ApplyDefparamsToInstance(
    const std::vector<DefParam>& defparams,
    const Instance& instance, Instance* out_instance,
    std::vector<DefParam>* child_defparams, Diagnostics* diagnostics) {
  if (!out_instance) {
    return false;
  }
  bool has_positional = false;
  for (const auto& override_item : out_instance->param_overrides) {
    if (override_item.name.empty()) {
      has_positional = true;
      break;
    }
  }
  for (const auto& defparam : defparams) {
    std::string tail;
    if (!MatchDefparamInstance(defparam.instance, instance.name, &tail)) {
      continue;
    }
    if (tail.empty()) {
      if (has_positional) {
        diagnostics->Add(
            Severity::kError,
            "defparam cannot target instance with positional overrides '" +
                instance.name + "'");
        return false;
      }
      bool replaced = false;
      for (auto& override_item : out_instance->param_overrides) {
        if (override_item.name == defparam.param) {
          override_item.expr =
              defparam.expr ? CloneExpr(*defparam.expr) : nullptr;
          replaced = true;
          break;
        }
      }
      if (!replaced) {
        ParamOverride override_item;
        override_item.name = defparam.param;
        if (defparam.expr) {
          override_item.expr = CloneExpr(*defparam.expr);
        }
        out_instance->param_overrides.push_back(std::move(override_item));
      }
      continue;
    }
    if (child_defparams) {
      DefParam child;
      child.instance = tail;
      child.param = defparam.param;
      child.line = defparam.line;
      child.column = defparam.column;
      if (defparam.expr) {
        child.expr = CloneExpr(*defparam.expr);
      }
      child_defparams->push_back(std::move(child));
    }
  }
  return true;
}

void ForceUnsizedWidth(Expr* expr, int width) {
  if (!expr) {
    return;
  }
  switch (expr->kind) {
    case ExprKind::kNumber:
      if (!expr->has_width) {
        expr->has_width = true;
        expr->number_width = width;
        if (width > 0 && width < 64) {
          uint64_t mask = (1ull << width) - 1ull;
          expr->number &= mask;
          expr->value_bits &= mask;
          expr->x_bits &= mask;
          expr->z_bits &= mask;
        }
      }
      return;
    case ExprKind::kString:
      return;
    case ExprKind::kUnary:
      ForceUnsizedWidth(expr->operand.get(), width);
      return;
    case ExprKind::kBinary:
      ForceUnsizedWidth(expr->lhs.get(), width);
      ForceUnsizedWidth(expr->rhs.get(), width);
      return;
    case ExprKind::kTernary:
      ForceUnsizedWidth(expr->condition.get(), width);
      ForceUnsizedWidth(expr->then_expr.get(), width);
      ForceUnsizedWidth(expr->else_expr.get(), width);
      return;
    case ExprKind::kSelect:
      ForceUnsizedWidth(expr->base.get(), width);
      ForceUnsizedWidth(expr->msb_expr.get(), width);
      ForceUnsizedWidth(expr->lsb_expr.get(), width);
      return;
    case ExprKind::kIndex:
      ForceUnsizedWidth(expr->base.get(), width);
      ForceUnsizedWidth(expr->index.get(), width);
      return;
    case ExprKind::kCall:
      for (auto& arg : expr->call_args) {
        ForceUnsizedWidth(arg.get(), width);
      }
      return;
    case ExprKind::kConcat:
      ForceUnsizedWidth(expr->repeat_expr.get(), width);
      for (auto& element : expr->elements) {
        ForceUnsizedWidth(element.get(), width);
      }
      return;
    case ExprKind::kIdentifier:
      return;
  }
}

bool FindTopModule(const Program& program, std::string* top_name,
                   Diagnostics* diagnostics) {
  std::unordered_set<std::string> instantiated;
  for (const auto& module : program.modules) {
    for (const auto& instance : module.instances) {
      instantiated.insert(instance.module_name);
    }
  }

  std::vector<const Module*> roots;
  roots.reserve(program.modules.size());
  for (const auto& module : program.modules) {
    if (instantiated.count(module.name) == 0 && !module.is_instantiated) {
      roots.push_back(&module);
    }
  }

  if (roots.empty()) {
    std::unordered_set<std::string> names;
    names.reserve(program.modules.size());
    for (const auto& module : program.modules) {
      names.insert(module.name);
    }
    std::unordered_map<std::string, std::vector<std::string>> graph;
    for (const auto& module : program.modules) {
      auto& edges = graph[module.name];
      for (const auto& instance : module.instances) {
        if (names.count(instance.module_name) > 0) {
          edges.push_back(instance.module_name);
        }
      }
    }

    enum class VisitState { kUnseen, kVisiting, kDone };
    std::unordered_map<std::string, VisitState> state;
    for (const auto& name : names) {
      state[name] = VisitState::kUnseen;
    }
    std::function<bool(const std::string&)> has_cycle =
        [&](const std::string& name) -> bool {
      auto it = state.find(name);
      if (it == state.end()) {
        return false;
      }
      if (it->second == VisitState::kVisiting) {
        return true;
      }
      if (it->second == VisitState::kDone) {
        return false;
      }
      it->second = VisitState::kVisiting;
      auto edge_it = graph.find(name);
      if (edge_it != graph.end()) {
        for (const auto& child : edge_it->second) {
          if (has_cycle(child)) {
            return true;
          }
        }
      }
      it->second = VisitState::kDone;
      return false;
    };

    for (const auto& name : names) {
      if (has_cycle(name)) {
        diagnostics->Add(Severity::kError,
                         "recursive module instantiation detected");
        return false;
      }
    }

    diagnostics->Add(Severity::kError, "no top-level module found");
    return false;
  }
  if (roots.size() > 1) {
    auto has_initial = [](const Module& module) -> bool {
      for (const auto& block : module.always_blocks) {
        if (block.edge == EdgeKind::kInitial) {
          return true;
        }
      }
      return false;
    };
    auto is_test = [](const std::string& name) -> bool {
      return name.rfind("test_", 0) == 0;
    };
    const Module* chosen = nullptr;
    for (const auto* module : roots) {
      if (has_initial(*module) && is_test(module->name)) {
        chosen = module;
        break;
      }
    }
    if (!chosen) {
      for (const auto* module : roots) {
        if (has_initial(*module)) {
          chosen = module;
          break;
        }
      }
    }
    if (!chosen) {
      for (const auto* module : roots) {
        if (is_test(module->name)) {
          chosen = module;
          break;
        }
      }
    }
    if (!chosen) {
      chosen = roots.front();
    }
    diagnostics->Add(Severity::kWarning,
                     "multiple top-level modules found; using '" +
                         chosen->name + "' (use --top <name> to override)");
    *top_name = chosen->name;
    return true;
  }
  *top_name = roots.front()->name;
  return true;
}

struct PortBinding {
  std::string signal;
};

struct ParamBindings {
  std::unordered_map<std::string, int64_t> values;
  std::unordered_map<std::string, uint64_t> real_values;
  std::unordered_map<std::string, std::unique_ptr<Expr>> exprs;
};

const std::unordered_map<std::string, std::string>* g_task_renames = nullptr;
/// The instance whose statements are being cloned, for "%m".
std::string g_scope_path;

std::unique_ptr<Expr> SimplifyExpr(std::unique_ptr<Expr> expr,
                                   const Module& module);
std::unique_ptr<Expr> MakeNumberExpr(uint64_t value);
std::unique_ptr<Expr> MakeNumberExprWidth(uint64_t value, int width);
std::unique_ptr<Expr> MakeNumberExprSignedWidth(int64_t value, int width);
double BitsToDouble(uint64_t bits);
uint64_t DoubleToBits(double value);
uint64_t MaskForWidth64(int width);
std::unique_ptr<Expr> MakeIdentifierExpr(const std::string& name);
std::unique_ptr<Expr> MakeRangeSelectExpr(std::unique_ptr<Expr> base, int msb,
                                          int lsb);
std::unique_ptr<Expr> MakeUnaryExpr(char op, std::unique_ptr<Expr> operand);
/// A value put into a variable of this width and sign; see ContextSizer.
std::unique_ptr<Expr> MakeCastExpr(std::unique_ptr<Expr> value, int width,
                                   bool is_signed) {
  if (value->kind == ExprKind::kNumber && value->has_width &&
      value->number_width == width && value->is_signed == is_signed) {
    return value;
  }
  auto cast = std::make_unique<Expr>();
  cast->kind = ExprKind::kUnary;
  cast->unary_op = 'K';
  cast->number_width = width;
  cast->is_signed = is_signed;
  cast->operand = std::move(value);
  return cast;
}
std::unique_ptr<Expr> MakeBinaryExpr(char op, std::unique_ptr<Expr> lhs,
                                     std::unique_ptr<Expr> rhs);
std::unique_ptr<Expr> MakeTernaryExpr(std::unique_ptr<Expr> condition,
                                      std::unique_ptr<Expr> then_expr,
                                      std::unique_ptr<Expr> else_expr);
std::unique_ptr<Expr> MakeAllXExpr(int width);
std::unique_ptr<Expr> MakeAllZExpr(int width);
std::unique_ptr<Expr> MakeRealLiteralExpr(double value);
using BindingMap = std::unordered_map<std::string, const Expr*>;
std::unique_ptr<Expr> CloneExprWithParams(
    const Expr& expr,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module* module,
    Diagnostics* diagnostics, const BindingMap* bindings);
std::unique_ptr<Expr> CloneExprWithParamsImpl(
    const Expr& expr,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module* module,
    Diagnostics* diagnostics, const BindingMap* bindings, int inline_depth);
void CollectIdentifiers(const Expr& expr,
                        std::unordered_set<std::string>* out);
void CollectAssignedSignals(const Statement& statement,
                            std::unordered_set<std::string>* out);
int SignalWidth(const Module& module, const std::string& name);
std::unique_ptr<Expr> TargetPart(const Expr& call);
bool ResolveRangeWidth(int default_width,
                       const std::shared_ptr<Expr>& msb_expr,
                       const std::shared_ptr<Expr>& lsb_expr,
                       const ParamBindings& params, const Module& module,
                       int* width_out, Diagnostics* diagnostics,
                       const std::string& context);
bool SignalIsReal(const Module& module, const std::string& name);
int ExprWidth(const Expr& expr, const Module& module);
bool ExprHasSystemCall(const Expr& expr);
bool CloneStatement(
    const Statement& statement,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module& source_module,
    const Module& flat_module, Statement* out, Diagnostics* diagnostics);
std::unique_ptr<Expr> TimeInUnits(std::unique_ptr<Expr> time,
                                  const Module& source);
bool EvalConstExprValueWithFunctions(const Expr& expr,
                                     const ParamBindings& params,
                                     const Module& module, int64_t* out_value,
                                     Diagnostics* diagnostics,
                                     const std::string& context);

ParamBindings CloneParamBindings(const ParamBindings& params) {
  ParamBindings out;
  out.values = params.values;
  out.real_values = params.real_values;
  out.exprs.reserve(params.exprs.size());
  for (const auto& entry : params.exprs) {
    out.exprs[entry.first] = gpga::CloneExpr(*entry.second);
  }
  return out;
}

bool TryEvalConstExprWithParams(const Expr& expr, const ParamBindings& params,
                                int64_t* out_value) {
  Diagnostics scratch;
  auto resolved = CloneExprWithParams(
      expr, [](const std::string& ident) { return ident; }, params, nullptr,
      &scratch, nullptr);
  if (!resolved) {
    return false;
  }
  ForceUnsizedWidth(resolved.get(), 32);
  std::string error;
  if (!gpga::EvalConstExpr(*resolved, {}, out_value, &error)) {
    return false;
  }
  return true;
}

bool ExprUsesRealConst(const Expr& expr, const ParamBindings& params) {
  switch (expr.kind) {
    case ExprKind::kIdentifier:
      return params.real_values.count(expr.ident) > 0;
    case ExprKind::kNumber:
      return expr.is_real_literal;
    case ExprKind::kUnary:
      if (expr.unary_op == '+' || expr.unary_op == '-' ||
          expr.unary_op == '!' || expr.unary_op == 'B') {
        return expr.operand ? ExprUsesRealConst(*expr.operand, params) : false;
      }
      return false;
    case ExprKind::kBinary:
      if (expr.op == '+' || expr.op == '-' || expr.op == '*' ||
          expr.op == '/' || expr.op == 'p' || expr.op == 'E' ||
          expr.op == 'N' || expr.op == 'C' || expr.op == 'c' ||
          expr.op == 'W' || expr.op == 'w' || expr.op == '<' ||
          expr.op == '>' || expr.op == 'L' || expr.op == 'G' ||
          expr.op == 'A' || expr.op == 'O') {
        return (expr.lhs && ExprUsesRealConst(*expr.lhs, params)) ||
               (expr.rhs && ExprUsesRealConst(*expr.rhs, params));
      }
      return false;
    case ExprKind::kTernary:
      return (expr.then_expr && ExprUsesRealConst(*expr.then_expr, params)) ||
             (expr.else_expr && ExprUsesRealConst(*expr.else_expr, params));
    case ExprKind::kCall:
      return expr.ident == "$realtime" || expr.ident == "$itor" ||
             expr.ident == "$bitstoreal" || expr.ident == "$rtoi" ||
             expr.ident == "$log10" || expr.ident == "$ln" ||
             expr.ident == "$exp" || expr.ident == "$sqrt" ||
             expr.ident == "$pow" || expr.ident == "$floor" ||
             expr.ident == "$ceil" || expr.ident == "$sin" ||
             expr.ident == "$cos" || expr.ident == "$tan" ||
             expr.ident == "$asin" || expr.ident == "$acos" ||
             expr.ident == "$atan" ||
             expr.ident == "$atan2" ||
             expr.ident == "$hypot" ||
             expr.ident == "$sinh" ||
             expr.ident == "$cosh" ||
             expr.ident == "$tanh" ||
             expr.ident == "$asinh" ||
             expr.ident == "$acosh" ||
             expr.ident == "$atanh";
    case ExprKind::kString:
    case ExprKind::kSelect:
    case ExprKind::kIndex:
    case ExprKind::kConcat:
      return false;
  }
  return false;
}

bool UsesReal(const Function& func) {
  auto real = [](const auto& list) {
    return std::any_of(list.begin(), list.end(),
                       [](const auto& var) { return var.is_real; });
  };
  return func.is_real || real(func.args) || real(func.locals);
}

/// Is there a call of a function that works with real numbers?
bool CallsRealFunction(const Expr& expr, const Module& module) {
  if (expr.kind == ExprKind::kCall) {
    const Function* func = FindFunction(module, expr.ident);
    if (func && UsesReal(*func)) {
      return true;
    }
  }
  for (const auto* part : {&expr.operand, &expr.lhs, &expr.rhs, &expr.condition,
                           &expr.then_expr, &expr.else_expr}) {
    if (*part && CallsRealFunction(**part, module)) {
      return true;
    }
  }
  for (const auto& arg : expr.call_args) {
    if (arg && CallsRealFunction(*arg, module)) {
      return true;
    }
  }
  return false;
}

bool EvalConstExprRealValue(const Expr& expr, const ParamBindings& params,
                            const Module& module, double* out_value,
                            Diagnostics* diagnostics) {
  if (!out_value) {
    return false;
  }
  if (CallsRealFunction(expr, module)) {
    auto inlined = CloneExprWithParams(
        expr, [](const std::string& ident) { return ident; }, params, &module,
        diagnostics, nullptr);
    return inlined && !CallsRealFunction(*inlined, module) &&
           EvalConstExprRealValue(*inlined, params, module, out_value,
                                  diagnostics);
  }
  if (!ExprUsesRealConst(expr, params)) {
    int64_t value = 0;
    if (!EvalConstExprValueWithFunctions(expr, params, module, &value,
                                         diagnostics,
                                         "real constant expression")) {
      return false;
    }
    *out_value = static_cast<double>(value);
    return true;
  }
  switch (expr.kind) {
    case ExprKind::kNumber: {
      if (expr.is_real_literal) {
        *out_value = BitsToDouble(expr.value_bits);
        return true;
      }
      if (expr.x_bits != 0 || expr.z_bits != 0) {
        diagnostics->Add(Severity::kError,
                         "x/z not allowed in real constant expression");
        return false;
      }
      *out_value = static_cast<double>(expr.number);
      return true;
    }
    case ExprKind::kIdentifier: {
      auto it = params.real_values.find(expr.ident);
      if (it != params.real_values.end()) {
        *out_value = BitsToDouble(it->second);
        return true;
      }
      auto int_it = params.values.find(expr.ident);
      if (int_it != params.values.end()) {
        *out_value = static_cast<double>(int_it->second);
        return true;
      }
      diagnostics->Add(Severity::kError,
                       "unknown parameter '" + expr.ident + "'");
      return false;
    }
    case ExprKind::kString:
      diagnostics->Add(Severity::kError,
                       "string literal not allowed in real constant expression");
      return false;
    case ExprKind::kUnary: {
      if (!expr.operand) {
        diagnostics->Add(Severity::kError,
                         "missing operand in real constant expression");
        return false;
      }
      double value = 0.0;
      if (!EvalConstExprRealValue(*expr.operand, params, module, &value,
                                  diagnostics)) {
        return false;
      }
      if (expr.unary_op == '+') {
        *out_value = value;
        return true;
      }
      if (expr.unary_op == '-') {
        *out_value = -value;
        return true;
      }
      if (expr.unary_op == '!' || expr.unary_op == 'B') {
        *out_value = (value == 0.0) ? 1.0 : 0.0;
        return true;
      }
      diagnostics->Add(Severity::kError,
                       "unsupported unary operator in real constant expression");
      return false;
    }
    case ExprKind::kBinary: {
      if (!expr.lhs || !expr.rhs) {
        diagnostics->Add(Severity::kError,
                         "missing operand in real constant expression");
        return false;
      }
      double lhs = 0.0;
      double rhs = 0.0;
      if (!EvalConstExprRealValue(*expr.lhs, params, module, &lhs,
                                  diagnostics) ||
          !EvalConstExprRealValue(*expr.rhs, params, module, &rhs,
                                  diagnostics)) {
        return false;
      }
      if (expr.op == '+' || expr.op == '-' || expr.op == '*' ||
          expr.op == '/') {
        switch (expr.op) {
          case '+':
            *out_value = lhs + rhs;
            break;
          case '-':
            *out_value = lhs - rhs;
            break;
          case '*':
            *out_value = lhs * rhs;
            break;
          case '/':
            *out_value = lhs / rhs;
            break;
        }
        return true;
      }
      if (expr.op == 'p') {
        *out_value = std::pow(lhs, rhs);
        return true;
      }
      if (expr.op == 'E' || expr.op == 'C' || expr.op == 'W') {
        *out_value = (lhs == rhs) ? 1.0 : 0.0;
        return true;
      }
      if (expr.op == 'N' || expr.op == 'c' || expr.op == 'w') {
        *out_value = (lhs != rhs) ? 1.0 : 0.0;
        return true;
      }
      if (expr.op == '<') {
        *out_value = (lhs < rhs) ? 1.0 : 0.0;
        return true;
      }
      if (expr.op == '>') {
        *out_value = (lhs > rhs) ? 1.0 : 0.0;
        return true;
      }
      if (expr.op == 'L') {
        *out_value = (lhs <= rhs) ? 1.0 : 0.0;
        return true;
      }
      if (expr.op == 'G') {
        *out_value = (lhs >= rhs) ? 1.0 : 0.0;
        return true;
      }
      if (expr.op == 'A') {
        *out_value = ((lhs != 0.0) && (rhs != 0.0)) ? 1.0 : 0.0;
        return true;
      }
      if (expr.op == 'O') {
        *out_value = ((lhs != 0.0) || (rhs != 0.0)) ? 1.0 : 0.0;
        return true;
      }
      diagnostics->Add(Severity::kError,
                       "unsupported binary operator in real constant expression");
      return false;
    }
    case ExprKind::kTernary: {
      double cond_value = 0.0;
      if (expr.condition &&
          !EvalConstExprRealValue(*expr.condition, params, module, &cond_value,
                                  diagnostics)) {
        return false;
      }
      bool cond = cond_value != 0.0;
      if (cond) {
        if (!expr.then_expr) {
          diagnostics->Add(
              Severity::kError,
              "missing then branch in real constant expression");
          return false;
        }
        return EvalConstExprRealValue(*expr.then_expr, params, module,
                                      out_value, diagnostics);
      }
      if (!expr.else_expr) {
        diagnostics->Add(Severity::kError,
                         "missing else branch in real constant expression");
        return false;
      }
      return EvalConstExprRealValue(*expr.else_expr, params, module, out_value,
                                    diagnostics);
    }
    case ExprKind::kCall: {
      if (expr.ident == "$realtime") {
        diagnostics->Add(Severity::kError,
                         "$realtime not allowed in real constant expression");
        return false;
      }
      if (expr.ident == "$itor") {
        if (!expr.call_args.empty() && expr.call_args.front()) {
          return EvalConstExprRealValue(*expr.call_args.front(), params, module,
                                        out_value, diagnostics);
        }
        *out_value = 0.0;
        return true;
      }
      if (expr.ident == "$bitstoreal") {
        if (!expr.call_args.empty() && expr.call_args.front()) {
          int64_t bits = 0;
          if (!TryEvalConstExprWithParams(*expr.call_args.front(), params,
                                          &bits)) {
            diagnostics->Add(
                Severity::kError,
                "$bitstoreal requires integer constant in real expression");
            return false;
          }
          *out_value = BitsToDouble(static_cast<uint64_t>(bits));
          return true;
        }
        *out_value = 0.0;
        return true;
      }
      if (expr.ident == "$rtoi") {
        if (!expr.call_args.empty() && expr.call_args.front()) {
          double value = 0.0;
          if (!EvalConstExprRealValue(*expr.call_args.front(), params, module,
                                      &value, diagnostics)) {
            return false;
          }
          *out_value = static_cast<double>(static_cast<int64_t>(value));
          return true;
        }
        *out_value = 0.0;
        return true;
      }
      if (expr.ident == "$log10" || expr.ident == "$ln" ||
          expr.ident == "$exp" || expr.ident == "$sqrt" ||
          expr.ident == "$floor" || expr.ident == "$ceil" ||
          expr.ident == "$sin" || expr.ident == "$cos" ||
          expr.ident == "$tan" || expr.ident == "$asin" ||
          expr.ident == "$acos" || expr.ident == "$atan" ||
          expr.ident == "$sinh" ||
          expr.ident == "$cosh" ||
          expr.ident == "$tanh" ||
          expr.ident == "$asinh" ||
          expr.ident == "$acosh" ||
          expr.ident == "$atanh") {
        double value = 0.0;
        if (!expr.call_args.empty() && expr.call_args.front()) {
          if (!EvalConstExprRealValue(*expr.call_args.front(), params, module,
                                      &value, diagnostics)) {
            return false;
          }
        }
        if (expr.ident == "$log10") {
          *out_value = std::log10(value);
        } else if (expr.ident == "$ln") {
          *out_value = std::log(value);
        } else if (expr.ident == "$exp") {
          *out_value = std::exp(value);
        } else if (expr.ident == "$sqrt") {
          *out_value = std::sqrt(value);
        } else if (expr.ident == "$floor") {
          *out_value = std::floor(value);
        } else if (expr.ident == "$ceil") {
          *out_value = std::ceil(value);
        } else if (expr.ident == "$sin") {
          *out_value = std::sin(value);
        } else if (expr.ident == "$cos") {
          *out_value = std::cos(value);
        } else if (expr.ident == "$tan") {
          *out_value = std::tan(value);
        } else if (expr.ident == "$asin") {
          *out_value = std::asin(value);
        } else if (expr.ident == "$acos") {
          *out_value = std::acos(value);
        } else if (expr.ident == "$atan") {
          *out_value = std::atan(value);
        } else if (expr.ident == "$sinh") {
          *out_value = std::sinh(value);
        } else if (expr.ident == "$cosh") {
          *out_value = std::cosh(value);
        } else if (expr.ident == "$tanh") {
          *out_value = std::tanh(value);
        } else if (expr.ident == "$asinh") {
          *out_value = std::asinh(value);
        } else if (expr.ident == "$acosh") {
          *out_value = std::acosh(value);
        } else if (expr.ident == "$atanh") {
          *out_value = std::atanh(value);
        } else {
          *out_value = 0.0;
        }
        return true;
      }
      if (expr.ident == "$pow" || expr.ident == "$atan2" ||
          expr.ident == "$hypot") {
        double base = 0.0;
        double exponent = 0.0;
        if (expr.call_args.size() > 0 && expr.call_args[0]) {
          if (!EvalConstExprRealValue(*expr.call_args[0], params, module, &base,
                                      diagnostics)) {
            return false;
          }
        }
        if (expr.call_args.size() > 1 && expr.call_args[1]) {
          if (!EvalConstExprRealValue(*expr.call_args[1], params, module,
                                      &exponent, diagnostics)) {
            return false;
          }
        }
        *out_value = expr.ident == "$atan2"   ? std::atan2(base, exponent)
                     : expr.ident == "$hypot" ? std::hypot(base, exponent)
                                              : std::pow(base, exponent);
        return true;
      }
      diagnostics->Add(Severity::kError,
                       "unsupported function '" + expr.ident +
                           "' in real constant expression");
      return false;
    }
    case ExprKind::kSelect:
    case ExprKind::kIndex:
    case ExprKind::kConcat:
      diagnostics->Add(Severity::kError,
                       "unsupported expression in real constant expression");
      return false;
  }
  return false;
}

struct ConstVar {
  int64_t value = 0;
  int width = 32;
  bool is_signed = false;
  bool initialized = false;
};

struct ConstScope {
  std::unordered_map<std::string, ConstVar> vars;
};

bool EvalConstExprInScope(const Expr& expr, const Module& module,
                          const ParamBindings& params, const ConstScope& scope,
                          int64_t* out_value, Diagnostics* diagnostics,
                          std::unordered_set<std::string>* call_stack);

bool EvalConstFunction(const Function& func, const Module& module,
                       const ParamBindings& params,
                       const std::vector<int64_t>& arg_values,
                       int64_t* out_value, Diagnostics* diagnostics,
                       std::unordered_set<std::string>* call_stack);

void ReplaceExprWithNumber(Expr* expr, int64_t value, int width) {
  if (!expr) {
    return;
  }
  uint64_t bits = static_cast<uint64_t>(value);
  if (width < 64) {
    bits &= MaskForWidth64(width);
  }
  expr->kind = ExprKind::kNumber;
  expr->number = bits;
  expr->value_bits = bits;
  expr->x_bits = 0;
  expr->z_bits = 0;
  expr->has_width = true;
  expr->number_width = width;
  expr->is_signed = false;
  expr->ident.clear();
  expr->call_args.clear();
  expr->elements.clear();
  expr->operand.reset();
  expr->lhs.reset();
  expr->rhs.reset();
  expr->condition.reset();
  expr->then_expr.reset();
  expr->else_expr.reset();
  expr->base.reset();
  expr->msb_expr.reset();
  expr->lsb_expr.reset();
  expr->index.reset();
  expr->repeat_expr.reset();
}

bool ResolveConstFunctionCalls(Expr* expr, const Module& module,
                               const ParamBindings& params,
                               const ConstScope& scope, Diagnostics* diagnostics,
                               std::unordered_set<std::string>* call_stack) {
  if (!expr) {
    return true;
  }
  switch (expr->kind) {
    case ExprKind::kCall: {
      if (!expr->ident.empty() && expr->ident.front() == '$') {
        if (expr->ident == "$rtoi") {
          if (expr->call_args.size() != 1 || !expr->call_args.front()) {
            diagnostics->Add(Severity::kError,
                             "$rtoi expects 1 argument in constant function");
            return false;
          }
          double value = 0.0;
          if (!EvalConstExprRealValue(*expr->call_args.front(), params, module,
                                      &value, diagnostics)) {
            return false;
          }
          ReplaceExprWithNumber(expr, static_cast<int64_t>(value), 32);
          return true;
        }
        if (expr->ident == "$gpga_part") {
          for (size_t i = 2; i < expr->call_args.size(); ++i) {
            int64_t width = 0;
            if (!EvalConstExprInScope(*expr->call_args[i], module, params,
                                      scope, &width, diagnostics, call_stack)) {
              return false;
            }
            expr->call_args[i] = MakeNumberExprSignedWidth(width, 32);
          }
          auto part = TargetPart(*expr);
          *expr = std::move(*part);
          return ResolveConstFunctionCalls(expr, module, params, scope,
                                           diagnostics, call_stack);
        }
        diagnostics->Add(Severity::kError,
                         "system function '" + expr->ident +
                             "' not allowed in constant function");
        return false;
      }
      const Function* func = FindFunction(module, expr->ident);
      if (!func) {
        diagnostics->Add(Severity::kError,
                         "unknown function '" + expr->ident + "'");
        return false;
      }
      std::vector<int64_t> arg_values;
      arg_values.reserve(expr->call_args.size());
      for (const auto& arg : expr->call_args) {
        int64_t value = 0;
        if (!arg || !EvalConstExprInScope(*arg, module, params, scope, &value,
                                          diagnostics, call_stack)) {
          return false;
        }
        arg_values.push_back(value);
      }
      int64_t result = 0;
      if (!EvalConstFunction(*func, module, params, arg_values, &result,
                             diagnostics, call_stack)) {
        return false;
      }
      ReplaceExprWithNumber(expr, result, func->width);
      return true;
    }
    case ExprKind::kUnary:
      return ResolveConstFunctionCalls(expr->operand.get(), module, params,
                                       scope, diagnostics, call_stack);
    case ExprKind::kBinary:
      return ResolveConstFunctionCalls(expr->lhs.get(), module, params, scope,
                                       diagnostics, call_stack) &&
             ResolveConstFunctionCalls(expr->rhs.get(), module, params, scope,
                                       diagnostics, call_stack);
    case ExprKind::kTernary:
      return ResolveConstFunctionCalls(expr->condition.get(), module, params,
                                       scope, diagnostics, call_stack) &&
             ResolveConstFunctionCalls(expr->then_expr.get(), module, params,
                                       scope, diagnostics, call_stack) &&
             ResolveConstFunctionCalls(expr->else_expr.get(), module, params,
                                       scope, diagnostics, call_stack);
    case ExprKind::kSelect:
      return ResolveConstFunctionCalls(expr->base.get(), module, params, scope,
                                       diagnostics, call_stack) &&
             ResolveConstFunctionCalls(expr->msb_expr.get(), module, params,
                                       scope, diagnostics, call_stack) &&
             ResolveConstFunctionCalls(expr->lsb_expr.get(), module, params,
                                       scope, diagnostics, call_stack);
    case ExprKind::kIndex:
      return ResolveConstFunctionCalls(expr->base.get(), module, params, scope,
                                       diagnostics, call_stack) &&
             ResolveConstFunctionCalls(expr->index.get(), module, params, scope,
                                       diagnostics, call_stack);
    case ExprKind::kConcat:
      for (const auto& element : expr->elements) {
        if (!ResolveConstFunctionCalls(element.get(), module, params, scope,
                                       diagnostics, call_stack)) {
          return false;
        }
      }
      return ResolveConstFunctionCalls(expr->repeat_expr.get(), module, params,
                                       scope, diagnostics, call_stack);
    case ExprKind::kIdentifier:
    case ExprKind::kNumber:
    case ExprKind::kString:
      return true;
  }
  return true;
}

bool EvalConstExprInScope(const Expr& expr, const Module& module,
                          const ParamBindings& params, const ConstScope& scope,
                          int64_t* out_value, Diagnostics* diagnostics,
                          std::unordered_set<std::string>* call_stack) {
  std::unordered_set<std::string> idents;
  CollectIdentifiers(expr, &idents);
  for (const auto& name : idents) {
    auto it = scope.vars.find(name);
    if (it != scope.vars.end()) {
      if (!it->second.initialized) {
        diagnostics->Add(Severity::kError,
                         "use of uninitialized variable '" + name +
                             "' in constant function");
        return false;
      }
      continue;
    }
    if (params.values.count(name) > 0) {
      continue;
    }
    if (params.real_values.count(name) > 0) {
      continue;
    }
    if (params.exprs.count(name) > 0) {
      continue;  // a long text or number
    }
    diagnostics->Add(Severity::kError,
                     "unknown identifier '" + name +
                         "' in constant function");
    return false;
  }

  auto resolved = CloneExpr(expr);
  std::function<void(std::unique_ptr<Expr>*)> fill =
      [&](std::unique_ptr<Expr>* part) {
        if (!*part) {
          return;
        }
        if ((*part)->kind == ExprKind::kIdentifier) {
          const std::string& name = (*part)->ident;
          auto it = params.exprs.find(name);
          if (it != params.exprs.end() && scope.vars.count(name) == 0 &&
              params.values.count(name) == 0 &&
              params.real_values.count(name) == 0) {
            *part = CloneExpr(*it->second);
          }
          return;
        }
        for (auto* inner :
             {&(*part)->operand, &(*part)->lhs, &(*part)->rhs,
              &(*part)->condition, &(*part)->then_expr, &(*part)->else_expr,
              &(*part)->base, &(*part)->index, &(*part)->msb_expr,
              &(*part)->lsb_expr, &(*part)->repeat_expr}) {
          fill(inner);
        }
        for (auto& element : (*part)->elements) {
          fill(&element);
        }
        for (auto& arg : (*part)->call_args) {
          fill(&arg);
        }
      };
  fill(&resolved);
  if (!ResolveConstFunctionCalls(resolved.get(), module, params, scope,
                                 diagnostics, call_stack)) {
    return false;
  }
  // Inside of { } a variable is as wide as it was declared.
  std::function<void(std::unique_ptr<Expr>*, bool)> widths =
      [&](std::unique_ptr<Expr>* part, bool joined) {
        if (!*part) {
          return;
        }
        Expr& node = **part;
        if (node.kind == ExprKind::kIdentifier) {
          auto it = scope.vars.find(node.ident);
          if (joined && it != scope.vars.end() && it->second.initialized &&
              it->second.width <= 64) {
            *part = MakeNumberExprWidth(
                static_cast<uint64_t>(it->second.value) &
                    MaskForWidth64(it->second.width),
                it->second.width);
          }
          return;
        }
        const int width = node.number_width;
        if (node.kind == ExprKind::kNumber && !joined && node.is_signed &&
            node.has_base && node.has_width && width > 0 && width < 64 &&
            (node.x_bits | node.z_bits) == 0u &&
            ((node.value_bits >> (width - 1)) & 1u) != 0u) {
          node.value_bits |= ~MaskForWidth64(width);  // 2'sb10 is -2
          node.number = node.value_bits;
          node.number_width = 64;
          return;
        }
        joined = joined || node.kind == ExprKind::kConcat;
        for (auto* inner : {&node.operand, &node.lhs, &node.rhs,
                            &node.condition, &node.then_expr, &node.else_expr,
                            &node.index, &node.msb_expr, &node.lsb_expr}) {
          widths(inner, joined);
        }
        if (node.base && node.base->kind != ExprKind::kIdentifier) {
          widths(&node.base, joined);
        }
        for (auto& element : node.elements) {
          widths(&element, true);
        }
      };
  widths(&resolved, false);
  std::unordered_map<std::string, int64_t> scope_values = params.values;
  for (const auto& entry : scope.vars) {
    if (entry.second.initialized) {
      int64_t value = entry.second.value;
      const int width = entry.second.width;
      if (width > 0 && width < 64) {
        const uint64_t bits =
            static_cast<uint64_t>(value) & MaskForWidth64(width);
        const bool minus =
            entry.second.is_signed && ((bits >> (width - 1)) & 1u) != 0u;
        value = static_cast<int64_t>(minus ? bits | ~MaskForWidth64(width)
                                           : bits);
      }
      scope_values[entry.first] = value;
    }
  }
  std::string error;
  if (!gpga::EvalConstExpr(*resolved, scope_values, out_value, &error)) {
    diagnostics->Add(Severity::kError, error + " in constant function");
    return false;
  }
  return true;
}

bool AssignConstVarValue(ConstScope* scope, const std::string& name,
                         int64_t value, Diagnostics* diagnostics) {
  if (!scope) {
    return false;
  }
  auto it = scope->vars.find(name);
  if (it == scope->vars.end()) {
    diagnostics->Add(Severity::kError,
                     "assignment to non-local '" + name +
                         "' in constant function");
    return false;
  }
  uint64_t bits = static_cast<uint64_t>(value);
  if (it->second.width < 64) {
    bits &= MaskForWidth64(it->second.width);
  }
  it->second.value = static_cast<int64_t>(bits);
  it->second.initialized = true;
  return true;
}

bool AssignConstVar(const SequentialAssign& assign, const Module& module,
                    const ParamBindings& params, ConstScope* scope,
                    Diagnostics* diagnostics,
                    std::unordered_set<std::string>* call_stack) {
  if (!scope || !assign.rhs) {
    return false;
  }
  if (!assign.lhs_indices.empty() || assign.lhs_indexed_range) {
    diagnostics->Add(Severity::kError,
                     "array assignment not supported in constant function");
    return false;
  }
  int64_t rhs_value = 0;
  if (!EvalConstExprInScope(*assign.rhs, module, params, *scope, &rhs_value,
                            diagnostics, call_stack)) {
    return false;
  }
  auto it = scope->vars.find(assign.lhs);
  if (it == scope->vars.end()) {
    diagnostics->Add(Severity::kError,
                     "assignment to non-local '" + assign.lhs +
                         "' in constant function");
    return false;
  }
  ConstVar& var = it->second;
  uint64_t bits = static_cast<uint64_t>(var.value);
  if (var.width < 64) {
    bits &= MaskForWidth64(var.width);
  }
  if (assign.lhs_index) {
    int64_t index = 0;
    if (!EvalConstExprInScope(*assign.lhs_index, module, params, *scope, &index,
                              diagnostics, call_stack)) {
      return false;
    }
    if (index < 0 || index >= var.width) {
      return true;
    }
    uint64_t mask = 1ull << static_cast<uint64_t>(index);
    if ((rhs_value & 1ll) != 0) {
      bits |= mask;
    } else {
      bits &= ~mask;
    }
    var.value = static_cast<int64_t>(bits);
    var.initialized = true;
    return true;
  }
  if (assign.lhs_has_range) {
    int64_t msb = assign.lhs_msb;
    int64_t lsb = assign.lhs_lsb;
    if (assign.lhs_indexed_range) {
      if (!assign.lhs_msb_expr || !assign.lhs_lsb_expr) {
        diagnostics->Add(Severity::kError,
                         "indexed part select missing bounds");
        return false;
      }
      if (!EvalConstExprInScope(*assign.lhs_msb_expr, module, params, *scope,
                                &msb, diagnostics, call_stack) ||
          !EvalConstExprInScope(*assign.lhs_lsb_expr, module, params, *scope,
                                &lsb, diagnostics, call_stack)) {
        return false;
      }
    }
    int64_t lo = std::min(msb, lsb);
    int64_t hi = std::max(msb, lsb);
    int width = static_cast<int>(hi - lo + 1);
    if (lo < 0 || hi >= var.width) {
      return true;
    }
    uint64_t mask = MaskForWidth64(width);
    uint64_t insert = static_cast<uint64_t>(rhs_value) & mask;
    bits &= ~(mask << static_cast<uint64_t>(lo));
    bits |= (insert << static_cast<uint64_t>(lo));
    var.value = static_cast<int64_t>(bits);
    var.initialized = true;
    return true;
  }
  return AssignConstVarValue(scope, assign.lhs, rhs_value, diagnostics);
}

bool EvalConstStatements(const std::vector<Statement>& statements,
                         const Module& module, const ParamBindings& params,
                         ConstScope* scope, Diagnostics* diagnostics,
                         std::unordered_set<std::string>* call_stack);

bool EvalConstStatement(const Statement& stmt, const Module& module,
                        const ParamBindings& params, ConstScope* scope,
                        Diagnostics* diagnostics,
                        std::unordered_set<std::string>* call_stack) {
  const int kMaxIterations = 1 << 20;
  switch (stmt.kind) {
    case StatementKind::kAssign:
      if (stmt.assign.nonblocking) {
        diagnostics->Add(Severity::kError,
                         "nonblocking assignment not allowed in constant "
                         "function");
        return false;
      }
      return AssignConstVar(stmt.assign, module, params, scope, diagnostics,
                            call_stack);
    case StatementKind::kIf: {
      int64_t cond = 0;
      if (stmt.condition &&
          !EvalConstExprInScope(*stmt.condition, module, params, *scope, &cond,
                                diagnostics, call_stack)) {
        return false;
      }
      const auto& branch = (cond != 0) ? stmt.then_branch : stmt.else_branch;
      return EvalConstStatements(branch, module, params, scope, diagnostics,
                                 call_stack);
    }
    case StatementKind::kBlock:
      return EvalConstStatements(stmt.block, module, params, scope, diagnostics,
                                 call_stack);
    case StatementKind::kFor: {
      if (!stmt.for_init_rhs) {
        diagnostics->Add(Severity::kError,
                         "missing for init in constant function");
        return false;
      }
      int64_t init_value = 0;
      if (!EvalConstExprInScope(*stmt.for_init_rhs, module, params, *scope,
                                &init_value, diagnostics, call_stack)) {
        return false;
      }
      if (!AssignConstVarValue(scope, stmt.for_init_lhs, init_value,
                               diagnostics)) {
        return false;
      }
      int iterations = 0;
      while (true) {
        int64_t cond = 0;
        if (stmt.for_condition &&
            !EvalConstExprInScope(*stmt.for_condition, module, params, *scope,
                                  &cond, diagnostics, call_stack)) {
          return false;
        }
        if (cond == 0) {
          break;
        }
        if (!EvalConstStatements(stmt.for_body, module, params, scope,
                                 diagnostics, call_stack)) {
          return false;
        }
        if (!stmt.for_step_rhs) {
          diagnostics->Add(Severity::kError,
                           "missing for step in constant function");
          return false;
        }
        int64_t step_value = 0;
        if (!EvalConstExprInScope(*stmt.for_step_rhs, module, params, *scope,
                                  &step_value, diagnostics, call_stack)) {
          return false;
        }
        if (!AssignConstVarValue(scope, stmt.for_step_lhs, step_value,
                                 diagnostics)) {
          return false;
        }
        if (++iterations > kMaxIterations) {
          diagnostics->Add(Severity::kError,
                           "for loop exceeded iteration limit in constant "
                           "function");
          return false;
        }
      }
      return true;
    }
    case StatementKind::kWhile: {
      int iterations = 0;
      while (true) {
        int64_t cond = 0;
        if (stmt.while_condition &&
            !EvalConstExprInScope(*stmt.while_condition, module, params, *scope,
                                  &cond, diagnostics, call_stack)) {
          return false;
        }
        if (cond == 0) {
          break;
        }
        if (!EvalConstStatements(stmt.while_body, module, params, scope,
                                 diagnostics, call_stack)) {
          return false;
        }
        if (++iterations > kMaxIterations) {
          diagnostics->Add(Severity::kError,
                           "while loop exceeded iteration limit in constant "
                           "function");
          return false;
        }
      }
      return true;
    }
    case StatementKind::kRepeat: {
      if (!stmt.repeat_count) {
        diagnostics->Add(Severity::kError,
                         "missing repeat count in constant function");
        return false;
      }
      int64_t count = 0;
      if (!EvalConstExprInScope(*stmt.repeat_count, module, params, *scope,
                                &count, diagnostics, call_stack)) {
        return false;
      }
      if (count < 0) {
        count = 0;
      }
      for (int64_t i = 0; i < count; ++i) {
        if (!EvalConstStatements(stmt.repeat_body, module, params, scope,
                                 diagnostics, call_stack)) {
          return false;
        }
      }
      return true;
    }
    case StatementKind::kCase:
    default:
      diagnostics->Add(Severity::kError,
                       "unsupported statement in constant function");
      return false;
  }
}

bool EvalConstStatements(const std::vector<Statement>& statements,
                         const Module& module, const ParamBindings& params,
                         ConstScope* scope, Diagnostics* diagnostics,
                         std::unordered_set<std::string>* call_stack) {
  for (const auto& stmt : statements) {
    if (!EvalConstStatement(stmt, module, params, scope, diagnostics,
                            call_stack)) {
      return false;
    }
  }
  return true;
}

bool EvalConstFunction(const Function& func, const Module& module,
                       const ParamBindings& params,
                       const std::vector<int64_t>& arg_values,
                       int64_t* out_value, Diagnostics* diagnostics,
                       std::unordered_set<std::string>* call_stack) {
  if (!call_stack) {
    return false;
  }
  std::string key = func.name;
  key.push_back('(');
  for (size_t i = 0; i < arg_values.size(); ++i) {
    if (i != 0) {
      key.push_back(',');
    }
    key += std::to_string(arg_values[i]);
  }
  key.push_back(')');
  if (call_stack->count(key) > 0) {
    diagnostics->Add(Severity::kError,
                     "recursive function '" + func.name +
                         "' not supported in constant evaluation");
    return false;
  }
  if (call_stack->size() > 1024) {
    diagnostics->Add(Severity::kError,
                     "function recursion too deep in constant evaluation");
    return false;
  }
  call_stack->insert(key);
  ConstScope scope;
  ConstVar out_var;
  out_var.width = func.width;
  out_var.is_signed = func.is_signed;
  out_var.initialized = false;
  scope.vars[func.name] = out_var;
  if (func.args.size() != arg_values.size()) {
    diagnostics->Add(Severity::kError,
                     "function '" + func.name + "' expects " +
                         std::to_string(func.args.size()) + " argument(s)");
    call_stack->erase(key);
    return false;
  }
  for (size_t i = 0; i < func.args.size(); ++i) {
    ConstVar arg;
    arg.width = func.args[i].width;
    arg.is_signed = func.args[i].is_signed;
    arg.value = arg_values[i];
    if (arg.width < 64) {
      arg.value =
          static_cast<int64_t>(static_cast<uint64_t>(arg.value) &
                               MaskForWidth64(arg.width));
    }
    arg.initialized = true;
    scope.vars[func.args[i].name] = arg;
  }
  for (const auto& local : func.locals) {
    ConstVar local_var;
    local_var.width = local.width;
    local_var.is_signed = local.is_signed;
    local_var.initialized = false;
    scope.vars[local.name] = local_var;
  }
  if (!EvalConstStatements(func.body, module, params, &scope, diagnostics,
                           call_stack)) {
    call_stack->erase(key);
    return false;
  }
  auto it = scope.vars.find(func.name);
  if (it == scope.vars.end() || !it->second.initialized) {
    diagnostics->Add(Severity::kError,
                     "function '" + func.name +
                         "' missing return assignment");
    call_stack->erase(key);
    return false;
  }
  if (out_value) {
    *out_value = it->second.value;
  }
  call_stack->erase(key);
  return true;
}

struct SymbolicVar {
  std::unique_ptr<Expr> expr;
  int width = 0;
  bool is_signed = false;
  bool is_real = false;
};

using SymbolicEnv = std::unordered_map<std::string, SymbolicVar>;

SymbolicEnv CloneSymbolicEnv(const SymbolicEnv& env) {
  SymbolicEnv out;
  out.reserve(env.size());
  for (const auto& entry : env) {
    SymbolicVar var;
    var.width = entry.second.width;
    var.is_signed = entry.second.is_signed;
    var.is_real = entry.second.is_real;
    if (entry.second.expr) {
      var.expr = gpga::CloneExpr(*entry.second.expr);
    }
    out.emplace(entry.first, std::move(var));
  }
  return out;
}

std::unique_ptr<Expr> CloneExprWithParamsImpl(
    const Expr& expr,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module* module,
    Diagnostics* diagnostics, const BindingMap* bindings, int inline_depth);

std::unique_ptr<Expr> CloneExprWithEnv(
    const Expr& expr,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module& module, const SymbolicEnv& env,
    Diagnostics* diagnostics, int inline_depth) {
  BindingMap bindings;
  bindings.reserve(env.size());
  for (const auto& entry : env) {
    if (entry.second.expr) {
      bindings[entry.first] = entry.second.expr.get();
    }
  }
  return CloneExprWithParamsImpl(expr, rename, params, &module, diagnostics,
                                 &bindings, inline_depth);
}

std::unique_ptr<Expr> MakeBoolExpr(std::unique_ptr<Expr> expr) {
  return MakeUnaryExpr('B', std::move(expr));
}

std::unique_ptr<Expr> MakeMaskExpr(int width, int target_width) {
  uint64_t mask = MaskForWidth64(width);
  return MakeNumberExprWidth(mask, target_width);
}

std::unique_ptr<Expr> BuildRangeAssignExpr(
    const Expr& base_expr, std::unique_ptr<Expr> rhs_expr,
    std::unique_ptr<Expr> lsb_expr, int slice_width, int base_width) {
  if (!rhs_expr || !lsb_expr) {
    return nullptr;
  }
  auto mask = MakeMaskExpr(slice_width, base_width);
  auto mask_shifted = MakeBinaryExpr('l', gpga::CloneExpr(*mask),
                                     gpga::CloneExpr(*lsb_expr));
  auto cleared = MakeBinaryExpr('&', gpga::CloneExpr(base_expr),
                                MakeUnaryExpr('~', std::move(mask_shifted)));
  auto rhs_masked = MakeBinaryExpr('&', std::move(rhs_expr), std::move(mask));
  auto shifted = MakeBinaryExpr('l', std::move(rhs_masked), std::move(lsb_expr));
  return MakeBinaryExpr('|', std::move(cleared), std::move(shifted));
}

bool TryEvalConstExprWithEnv(const Expr& expr, const ParamBindings& params,
                             const Module& module, const SymbolicEnv& env,
                             int64_t* out_value, Diagnostics* diagnostics,
                             int inline_depth) {
  auto resolved = CloneExprWithEnv(expr, [](const std::string& ident) { return ident; },
                                   params, module, env, diagnostics, inline_depth);
  if (!resolved) {
    return false;
  }
  std::string error;
  if (!gpga::EvalConstExpr(*resolved, params.values, out_value, &error)) {
    return false;
  }
  return true;
}

bool AssignSymbolic(const SequentialAssign& assign, const Module& module,
                    const ParamBindings& params,
                    const std::function<std::string(const std::string&)>& rename,
                    SymbolicEnv* env, Diagnostics* diagnostics,
                    int inline_depth) {
  if (!env) {
    return false;
  }
  auto it = env->find(assign.lhs);
  if (it == env->end()) {
    diagnostics->Add(Severity::kError,
                     "assignment to non-local '" + assign.lhs +
                         "' in function body");
    return false;
  }
  if (!assign.rhs) {
    it->second.expr = it->second.is_real ? MakeRealLiteralExpr(0.0)
                                         : MakeAllXExpr(it->second.width);
    return true;
  }
  auto rhs = CloneExprWithEnv(*assign.rhs, rename, params, module, *env,
                              diagnostics, inline_depth);
  if (!rhs) {
    return false;
  }
  if (!assign.lhs_indices.empty() || assign.lhs_indexed_range) {
    diagnostics->Add(Severity::kError,
                     "array assignment not supported in function body");
    return false;
  }
  if (it->second.is_real &&
      (assign.lhs_index || assign.lhs_has_range)) {
    diagnostics->Add(Severity::kError,
                     "bit/part select not allowed on real in function body");
    return false;
  }
  if (assign.lhs_index) {
    auto idx = CloneExprWithEnv(*assign.lhs_index, rename, params, module, *env,
                                diagnostics, inline_depth);
    if (!idx) {
      return false;
    }
    auto updated = BuildRangeAssignExpr(*it->second.expr, std::move(rhs),
                                        std::move(idx), 1, it->second.width);
    if (!updated) {
      return false;
    }
    it->second.expr = std::move(updated);
    return true;
  }
  if (assign.lhs_has_range) {
    int64_t msb = assign.lhs_msb;
    int64_t lsb = assign.lhs_lsb;
    std::unique_ptr<Expr> lsb_expr;
    int width = 0;
    if (assign.lhs_indexed_range) {
      if (!assign.lhs_lsb_expr) {
        diagnostics->Add(Severity::kError,
                         "indexed part select missing lsb");
        return false;
      }
      lsb_expr = CloneExprWithEnv(*assign.lhs_lsb_expr, rename, params, module,
                                  *env, diagnostics, inline_depth);
      width = assign.lhs_indexed_width;
    } else {
      int lo = std::min(msb, lsb);
      int hi = std::max(msb, lsb);
      width = hi - lo + 1;
      lsb_expr = MakeNumberExpr(static_cast<uint64_t>(lo));
    }
    auto updated = BuildRangeAssignExpr(*it->second.expr, std::move(rhs),
                                        std::move(lsb_expr), width,
                                        it->second.width);
    if (!updated) {
      return false;
    }
    it->second.expr = std::move(updated);
    return true;
  }
  it->second.expr = it->second.is_real
                        ? std::move(rhs)
                        : MakeCastExpr(std::move(rhs), it->second.width,
                                       it->second.is_signed);
  return true;
}

bool EvalSymbolicStatements(const std::vector<Statement>& statements,
                            const Module& module, const ParamBindings& params,
                            const std::function<std::string(const std::string&)>& rename,
                            SymbolicEnv* env, Diagnostics* diagnostics,
                            int inline_depth);

bool EvalSymbolicStatement(const Statement& stmt, const Module& module,
                           const ParamBindings& params,
                           const std::function<std::string(const std::string&)>& rename,
                           SymbolicEnv* env, Diagnostics* diagnostics,
                           int inline_depth) {
  const int kMaxIterations = 1 << 20;
  switch (stmt.kind) {
    case StatementKind::kAssign:
      if (stmt.assign.nonblocking) {
        diagnostics->Add(Severity::kError,
                         "nonblocking assignment not allowed in function body");
        return false;
      }
      return AssignSymbolic(stmt.assign, module, params, rename, env,
                            diagnostics, inline_depth);
    case StatementKind::kIf: {
      std::unique_ptr<Expr> cond_expr;
      if (stmt.condition) {
        cond_expr = CloneExprWithEnv(*stmt.condition, rename, params, module,
                                     *env, diagnostics, inline_depth);
      } else {
        cond_expr = MakeNumberExpr(0u);
      }
      if (!cond_expr) {
        return false;
      }
      SymbolicEnv then_env = CloneSymbolicEnv(*env);
      SymbolicEnv else_env = CloneSymbolicEnv(*env);
      if (!EvalSymbolicStatements(stmt.then_branch, module, params, rename,
                                  &then_env, diagnostics, inline_depth)) {
        return false;
      }
      if (!EvalSymbolicStatements(stmt.else_branch, module, params, rename,
                                  &else_env, diagnostics, inline_depth)) {
        return false;
      }
      auto cond_bool = MakeBoolExpr(std::move(cond_expr));
      std::unordered_set<std::string> assigned;
      CollectAssignedSignals(stmt, &assigned);
      for (auto& entry : *env) {
        if (assigned.count(entry.first) == 0) {
          continue;
        }
        auto then_it = then_env.find(entry.first);
        auto else_it = else_env.find(entry.first);
        if (then_it == then_env.end() || else_it == else_env.end()) {
          continue;
        }
        if (!then_it->second.expr || !else_it->second.expr) {
          continue;
        }
        auto cond_clone = gpga::CloneExpr(*cond_bool);
        entry.second.expr = MakeTernaryExpr(
            std::move(cond_clone), gpga::CloneExpr(*then_it->second.expr),
            gpga::CloneExpr(*else_it->second.expr));
      }
      return true;
    }
    case StatementKind::kBlock:
      return EvalSymbolicStatements(stmt.block, module, params, rename, env,
                                    diagnostics, inline_depth);
    case StatementKind::kFor: {
      if (!stmt.for_init_rhs || !stmt.for_step_rhs || !stmt.for_condition) {
        diagnostics->Add(Severity::kError,
                         "incomplete for loop in function body");
        return false;
      }
      int64_t init_value = 0;
      if (!TryEvalConstExprWithEnv(*stmt.for_init_rhs, params, module, *env,
                                   &init_value, diagnostics, inline_depth)) {
        diagnostics->Add(Severity::kError,
                         "for init must be constant in function body");
        return false;
      }
      SequentialAssign init_assign;
      init_assign.lhs = stmt.for_init_lhs;
      init_assign.rhs = MakeNumberExprSignedWidth(init_value, 32);
      if (!AssignSymbolic(init_assign, module, params, rename, env, diagnostics,
                          inline_depth)) {
        return false;
      }
      int iterations = 0;
      while (true) {
        int64_t cond_value = 0;
        if (!TryEvalConstExprWithEnv(*stmt.for_condition, params, module, *env,
                                     &cond_value, diagnostics, inline_depth)) {
          diagnostics->Add(Severity::kError,
                           "for condition must be constant in function body");
          return false;
        }
        if (cond_value == 0) {
          break;
        }
        if (!EvalSymbolicStatements(stmt.for_body, module, params, rename, env,
                                    diagnostics, inline_depth)) {
          return false;
        }
        int64_t step_value = 0;
        if (!TryEvalConstExprWithEnv(*stmt.for_step_rhs, params, module, *env,
                                     &step_value, diagnostics, inline_depth)) {
          diagnostics->Add(Severity::kError,
                           "for step must be constant in function body");
          return false;
        }
        SequentialAssign step_assign;
        step_assign.lhs = stmt.for_step_lhs;
        step_assign.rhs = MakeNumberExprSignedWidth(step_value, 32);
        if (!AssignSymbolic(step_assign, module, params, rename, env,
                            diagnostics, inline_depth)) {
          return false;
        }
        if (++iterations > kMaxIterations) {
          diagnostics->Add(Severity::kError,
                           "for loop exceeded iteration limit in function body");
          return false;
        }
      }
      return true;
    }
    case StatementKind::kWhile: {
      int iterations = 0;
      while (true) {
        if (!stmt.while_condition) {
          diagnostics->Add(Severity::kError,
                           "missing while condition in function body");
          return false;
        }
        int64_t cond_value = 0;
        if (!TryEvalConstExprWithEnv(*stmt.while_condition, params, module,
                                     *env, &cond_value, diagnostics,
                                     inline_depth)) {
          diagnostics->Add(Severity::kError,
                           "while condition must be constant in function body");
          return false;
        }
        if (cond_value == 0) {
          break;
        }
        if (!EvalSymbolicStatements(stmt.while_body, module, params, rename,
                                    env, diagnostics, inline_depth)) {
          return false;
        }
        if (++iterations > kMaxIterations) {
          diagnostics->Add(Severity::kError,
                           "while loop exceeded iteration limit in function body");
          return false;
        }
      }
      return true;
    }
    case StatementKind::kRepeat: {
      if (!stmt.repeat_count) {
        diagnostics->Add(Severity::kError,
                         "missing repeat count in function body");
        return false;
      }
      int64_t count = 0;
      if (!TryEvalConstExprWithEnv(*stmt.repeat_count, params, module, *env,
                                   &count, diagnostics, inline_depth)) {
        diagnostics->Add(Severity::kError,
                         "repeat count must be constant in function body");
        return false;
      }
      if (count < 0) {
        count = 0;
      }
      for (int64_t i = 0; i < count; ++i) {
        if (!EvalSymbolicStatements(stmt.repeat_body, module, params, rename,
                                    env, diagnostics, inline_depth)) {
          return false;
        }
      }
      return true;
    }
    case StatementKind::kCase:
    default:
      diagnostics->Add(Severity::kError,
                       "unsupported statement in function body");
      return false;
  }
}

bool EvalSymbolicStatements(const std::vector<Statement>& statements,
                            const Module& module, const ParamBindings& params,
                            const std::function<std::string(const std::string&)>& rename,
                            SymbolicEnv* env, Diagnostics* diagnostics,
                            int inline_depth) {
  for (const auto& stmt : statements) {
    if (!EvalSymbolicStatement(stmt, module, params, rename, env, diagnostics,
                               inline_depth)) {
      return false;
    }
  }
  return true;
}

std::unique_ptr<Expr> InlineFunctionExpr(
    const Function& func, std::vector<std::unique_ptr<Expr>> arg_exprs,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module& module,
    Diagnostics* diagnostics, int inline_depth) {
  const int kMaxInlineDepth = 32;
  if (inline_depth > kMaxInlineDepth) {
    diagnostics->Add(Severity::kError,
                     "function call nesting too deep in '" + func.name + "'");
    return nullptr;
  }
  if (func.args.size() != arg_exprs.size()) {
    diagnostics->Add(Severity::kError,
                     "function '" + func.name + "' expects " +
                         std::to_string(func.args.size()) + " argument(s)");
    return nullptr;
  }
  // A parameter may give the widths, and an instance the parameter.
  auto width_of = [&](int width, const std::shared_ptr<Expr>& msb,
                      const std::shared_ptr<Expr>& lsb) {
    int resolved = width;
    return ResolveRangeWidth(width, msb, lsb, params, module, &resolved,
                             diagnostics, "function '" + func.name + "' width")
               ? resolved
               : width;
  };
  const int result_width = width_of(func.width, func.msb_expr, func.lsb_expr);
  SymbolicEnv env;
  env.reserve(func.args.size() + func.locals.size() + 1);
  for (size_t i = 0; i < func.args.size(); ++i) {
    SymbolicVar arg;
    arg.width = width_of(func.args[i].width, func.args[i].msb_expr,
                         func.args[i].lsb_expr);
    arg.is_signed = func.args[i].is_signed;
    arg.is_real = func.args[i].is_real;
    arg.expr = arg.is_real ? std::move(arg_exprs[i])
                           : MakeCastExpr(std::move(arg_exprs[i]), arg.width,
                                          arg.is_signed);
    env.emplace(func.args[i].name, std::move(arg));
  }
  for (const auto& local : func.locals) {
    SymbolicVar var;
    var.width = width_of(local.width, local.msb_expr, local.lsb_expr);
    var.is_signed = local.is_signed;
    var.is_real = local.is_real;
    var.expr =
        local.is_real ? MakeRealLiteralExpr(0.0) : MakeAllXExpr(var.width);
    env.emplace(local.name, std::move(var));
  }
  SymbolicVar ret;
  ret.width = result_width;
  ret.is_signed = func.is_signed;
  ret.is_real = func.is_real;
  ret.expr = func.is_real ? MakeRealLiteralExpr(0.0)
                          : MakeAllXExpr(result_width);
  env.emplace(func.name, std::move(ret));

  if (!EvalSymbolicStatements(func.body, module, params, rename, &env,
                              diagnostics, inline_depth)) {
    return nullptr;
  }
  auto it = env.find(func.name);
  if (it == env.end() || !it->second.expr) {
    return func.is_real ? MakeRealLiteralExpr(0.0)
                        : MakeAllXExpr(result_width);
  }
  return gpga::CloneExpr(*it->second.expr);
}

void UpdateBindingsFromStatement(const Statement& statement,
                                 const Module& flat_module,
                                 ParamBindings* params) {
  if (statement.kind == StatementKind::kAssign ||
      statement.kind == StatementKind::kForce ||
      statement.kind == StatementKind::kRelease) {
    const auto& assign = statement.assign;
    if (params->values.count(assign.lhs) == 0 &&
        params->real_values.count(assign.lhs) == 0 &&
        params->exprs.count(assign.lhs) == 0) {
      return;
    }
    bool lhs_real = SignalIsReal(flat_module, assign.lhs);
    if (assign.nonblocking || assign.lhs_index ||
        !assign.lhs_indices.empty() || assign.lhs_has_range || !assign.rhs) {
      params->values.erase(assign.lhs);
      params->real_values.erase(assign.lhs);
      params->exprs.erase(assign.lhs);
      return;
    }
    if (assign.rhs && ExprHasSystemCall(*assign.rhs)) {
      params->values.erase(assign.lhs);
      params->real_values.erase(assign.lhs);
      params->exprs.erase(assign.lhs);
      return;
    }
    if (lhs_real) {
      Diagnostics scratch;
      double value = 0.0;
      if (EvalConstExprRealValue(*assign.rhs, *params, flat_module, &value,
                                 &scratch)) {
        params->real_values[assign.lhs] = DoubleToBits(value);
        params->exprs[assign.lhs] = MakeRealLiteralExpr(value);
      } else {
        params->real_values.erase(assign.lhs);
        params->exprs.erase(assign.lhs);
      }
      params->values.erase(assign.lhs);
      return;
    }
    int64_t value = 0;
    bool rhs_real = ExprUsesRealConst(*assign.rhs, *params);
    if (rhs_real) {
      Diagnostics scratch;
      double real_value = 0.0;
      if (EvalConstExprRealValue(*assign.rhs, *params, flat_module,
                                 &real_value, &scratch)) {
        value = static_cast<int64_t>(real_value);
        params->values[assign.lhs] = value;
        int width = SignalWidth(flat_module, assign.lhs);
        params->exprs[assign.lhs] = MakeNumberExprSignedWidth(value, width);
      } else {
        params->values.erase(assign.lhs);
        params->exprs.erase(assign.lhs);
      }
    } else if (TryEvalConstExprWithParams(*assign.rhs, *params, &value)) {
      params->values[assign.lhs] = value;
      int width = SignalWidth(flat_module, assign.lhs);
      params->exprs[assign.lhs] = MakeNumberExprSignedWidth(value, width);
    } else {
      params->values.erase(assign.lhs);
      params->exprs.erase(assign.lhs);
    }
    params->real_values.erase(assign.lhs);
    return;
  }
  if (statement.kind == StatementKind::kBlock) {
    for (const auto& inner : statement.block) {
      UpdateBindingsFromStatement(inner, flat_module, params);
    }
    return;
  }
  std::unordered_set<std::string> assigned;
  CollectAssignedSignals(statement, &assigned);
  for (const auto& name : assigned) {
    params->values.erase(name);
    params->real_values.erase(name);
    params->exprs.erase(name);
  }
}

bool CloneStatementList(
    const std::vector<Statement>& statements,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module& source_module,
    const Module& flat_module,
    std::vector<Statement>* out, Diagnostics* diagnostics) {
  ParamBindings current = CloneParamBindings(params);
  for (const auto& stmt : statements) {
    Statement cloned;
    if (!CloneStatement(stmt, rename, current, source_module, flat_module,
                        &cloned, diagnostics)) {
      return false;
    }
    out->push_back(std::move(cloned));
    UpdateBindingsFromStatement(stmt, flat_module, &current);
  }
  return true;
}

bool EvalConstExprValue(const Expr& expr, const ParamBindings& params,
                        int64_t* out_value, Diagnostics* diagnostics,
                        const std::string& context) {
  auto widened = gpga::CloneExpr(expr);
  ForceUnsizedWidth(widened.get(), 32);
  std::string error;
  if (!gpga::EvalConstExpr(*widened, params.values, out_value, &error)) {
    diagnostics->Add(Severity::kError, error + " in " + context);
    return false;
  }
  return true;
}

bool EvalConstExprValueWithFunctions(const Expr& expr,
                                     const ParamBindings& params,
                                     const Module& module, int64_t* out_value,
                                     Diagnostics* diagnostics,
                                     const std::string& context) {
  ConstScope scope;
  std::unordered_set<std::string> call_stack;
  if (!EvalConstExprInScope(expr, module, params, scope, out_value, diagnostics,
                            &call_stack)) {
    diagnostics->Add(Severity::kError, "failed to evaluate " + context);
    return false;
  }
  return true;
}

bool EvalConstExprRealValueWithFunctions(
    const Expr& expr, const ParamBindings& params, const Module& module,
    double* out_value, Diagnostics* diagnostics, const std::string& context) {
  if (!EvalConstExprRealValue(expr, params, module, out_value, diagnostics)) {
    diagnostics->Add(Severity::kError, "failed to evaluate " + context);
    return false;
  }
  return true;
}

bool EvalConstExprWithParams(const Expr& expr, const ParamBindings& params,
                             int64_t* out_value, Diagnostics* diagnostics,
                             const std::string& context) {
  auto resolved = CloneExprWithParams(
      expr, [](const std::string& ident) { return ident; }, params, nullptr,
      diagnostics, nullptr);
  if (!resolved) {
    return false;
  }
  ForceUnsizedWidth(resolved.get(), 32);
  std::string error;
  if (!gpga::EvalConstExpr(*resolved, {}, out_value, &error)) {
    if (context == "repeat count" &&
        error.rfind("unknown parameter '", 0) == 0) {
      return false;
    }
    diagnostics->Add(Severity::kError, error + " in " + context);
    return false;
  }
  return true;
}

bool ResolveRangeWidth(int default_width,
                       const std::shared_ptr<Expr>& msb_expr,
                       const std::shared_ptr<Expr>& lsb_expr,
                       const ParamBindings& params, const Module& module,
                       int* width_out, Diagnostics* diagnostics,
                       const std::string& context) {
  if (!msb_expr || !lsb_expr) {
    *width_out = default_width;
    return true;
  }
  int64_t msb = 0;
  int64_t lsb = 0;
  if (!EvalConstExprValueWithFunctions(*msb_expr, params, module, &msb,
                                       diagnostics, context + " msb")) {
    return false;
  }
  if (!EvalConstExprValueWithFunctions(*lsb_expr, params, module, &lsb,
                                       diagnostics, context + " lsb")) {
    return false;
  }
  int64_t width64 = msb >= lsb ? (msb - lsb + 1) : (lsb - msb + 1);
  if (width64 <= 0 || width64 > 0x7FFFFFFF) {
    diagnostics->Add(Severity::kError,
                     "invalid range width in " + context);
    return false;
  }
  *width_out = static_cast<int>(width64);
  return true;
}

bool ResolveArrayDims(const Net& net, const ParamBindings& params,
                      const Module& module, std::vector<int>* dims_out,
                      Diagnostics* diagnostics, const std::string& context) {
  dims_out->clear();
  if (net.array_dims.empty()) {
    return true;
  }
  dims_out->reserve(net.array_dims.size());
  for (size_t i = 0; i < net.array_dims.size(); ++i) {
    const auto& dim = net.array_dims[i];
    int size = dim.size;
    if (!ResolveRangeWidth(dim.size, dim.msb_expr, dim.lsb_expr, params, module,
                           &size, diagnostics,
                           context + " dim[" + std::to_string(i) + "]")) {
      return false;
    }
    if (size <= 0) {
      diagnostics->Add(Severity::kError,
                       "invalid array dimension in " + context);
      return false;
    }
    dims_out->push_back(size);
  }
  return true;
}

bool ResolveRangeBounds(const std::shared_ptr<Expr>& msb_expr,
                        const std::shared_ptr<Expr>& lsb_expr, int width,
                        const ParamBindings& params, const Module& module,
                        int* msb_out, int* lsb_out, Diagnostics* diagnostics,
                        const std::string& context) {
  if (msb_expr && lsb_expr) {
    int64_t msb = 0;
    int64_t lsb = 0;
    if (!EvalConstExprValueWithFunctions(*msb_expr, params, module, &msb,
                                         diagnostics, context + " msb")) {
      return false;
    }
    if (!EvalConstExprValueWithFunctions(*lsb_expr, params, module, &lsb,
                                         diagnostics, context + " lsb")) {
      return false;
    }
    *msb_out = static_cast<int>(msb);
    *lsb_out = static_cast<int>(lsb);
    return true;
  }
  if (width > 0) {
    *msb_out = width - 1;
    *lsb_out = 0;
    return true;
  }
  diagnostics->Add(Severity::kError,
                   "invalid range bounds in " + context);
  return false;
}

bool ResolvePackedBounds(const Module& module, const ParamBindings& params,
                         const std::string& name, int* msb_out, int* lsb_out,
                         Diagnostics* diagnostics, const std::string& context) {
  if (const Net* net = FindNet(module, name)) {
    return ResolveRangeBounds(net->msb_expr, net->lsb_expr, net->width, params,
                              module, msb_out, lsb_out, diagnostics, context);
  }
  if (const Port* port = FindPort(module, name)) {
    return ResolveRangeBounds(port->msb_expr, port->lsb_expr, port->width,
                              params, module, msb_out, lsb_out, diagnostics,
                              context);
  }
  diagnostics->Add(Severity::kError,
                   "unknown signal '" + name + "' in " + context);
  return false;
}

bool ResolveArrayBounds(const Module& module, const ParamBindings& params,
                        const std::string& name, int* msb_out, int* lsb_out,
                        Diagnostics* diagnostics, const std::string& context) {
  const Net* net = FindNet(module, name);
  if (!net || net->array_dims.empty()) {
    return false;
  }
  const ArrayDim& dim = net->array_dims.front();
  std::shared_ptr<Expr> msb_expr = dim.msb_expr;
  std::shared_ptr<Expr> lsb_expr = dim.lsb_expr;
  int size = dim.size;
  if (msb_expr && lsb_expr) {
    return ResolveRangeBounds(msb_expr, lsb_expr, size, params, module, msb_out,
                              lsb_out, diagnostics, context);
  }
  if (size > 0) {
    *msb_out = size - 1;
    *lsb_out = 0;
    return true;
  }
  diagnostics->Add(Severity::kError,
                   "invalid array bounds in " + context);
  return false;
}

bool ResolveArraySize(const Net& net, const ParamBindings& params,
                      const Module& module, int* size_out,
                      Diagnostics* diagnostics, const std::string& context) {
  if (net.array_dims.empty()) {
    *size_out = net.array_size;
    return true;
  }
  std::vector<int> dims;
  if (!ResolveArrayDims(net, params, module, &dims, diagnostics, context)) {
    return false;
  }
  int64_t total = 1;
  for (int dim : dims) {
    if (dim <= 0 || total > (0x7FFFFFFF / dim)) {
      diagnostics->Add(Severity::kError,
                       "array size overflow in " + context);
      return false;
    }
    total *= dim;
  }
  if (total <= 0 || total > 0x7FFFFFFF) {
    diagnostics->Add(Severity::kError,
                     "array size overflow in " + context);
    return false;
  }
  *size_out = static_cast<int>(total);
  return true;
}

std::unique_ptr<Expr> LowerSystemFunctionCall(
    const Expr& expr,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module& module,
    Diagnostics* diagnostics, const BindingMap* bindings, int inline_depth) {
  auto make_u32 = [&](uint64_t value) -> std::unique_ptr<Expr> {
    return MakeNumberExprWidth(value, 32);
  };
  auto make_u64 = [&](uint64_t value) -> std::unique_ptr<Expr> {
    return MakeNumberExprWidth(value, 64);
  };
  auto make_zero = [&]() -> std::unique_ptr<Expr> { return make_u32(0u); };

  std::vector<std::unique_ptr<Expr>> arg_clones;
  arg_clones.reserve(expr.call_args.size());
  for (const auto& arg : expr.call_args) {
    auto cloned = CloneExprWithParamsImpl(*arg, rename, params, &module,
                                          diagnostics, bindings, inline_depth);
    if (!cloned) {
      return nullptr;
    }
    arg_clones.push_back(std::move(cloned));
  }

  auto get_identity_arg = [&](size_t index) -> std::unique_ptr<Expr> {
    if (index >= expr.call_args.size()) {
      return nullptr;
    }
    return CloneExprWithParamsImpl(*expr.call_args[index],
                                   [](const std::string& ident) { return ident; },
                                   params, &module, diagnostics, nullptr,
                                   inline_depth);
  };

  if (expr.ident == "$bits") {
    if (expr.call_args.size() != 1) {
      diagnostics->Add(Severity::kError,
                       "$bits expects 1 argument");
      return nullptr;
    }
    auto resolved = get_identity_arg(0);
    if (!resolved) {
      return nullptr;
    }
    int width = ExprWidth(*resolved, module);
    if (resolved->kind == ExprKind::kIdentifier) {
      const Net* net = FindNet(module, resolved->ident);
      if (net && !ResolveRangeWidth(net->width, net->msb_expr, net->lsb_expr,
                                    params, module, &width, diagnostics,
                                    "net '" + net->name + "'")) {
        return nullptr;
      }
    }
    return make_u32(static_cast<uint64_t>(width));
  }
  if (expr.ident == "$size") {
    if (expr.call_args.size() != 1) {
      diagnostics->Add(Severity::kError,
                       "$size expects 1 argument");
      return nullptr;
    }
    const Expr* arg = expr.call_args[0].get();
    if (arg && arg->kind == ExprKind::kIdentifier) {
      const Net* net = FindNet(module, arg->ident);
      if (net && !net->array_dims.empty()) {
        std::vector<int> dims;
        if (!ResolveArrayDims(*net, params, module, &dims, diagnostics,
                              "$size")) {
          return nullptr;
        }
        if (!dims.empty()) {
          return make_u32(static_cast<uint64_t>(dims.front()));
        }
      }
    }
    return make_u32(1u);
  }
  if (expr.ident == "$dimensions") {
    if (expr.call_args.size() != 1) {
      diagnostics->Add(Severity::kError,
                       "$dimensions expects 1 argument");
      return nullptr;
    }
    const Expr* arg = expr.call_args[0].get();
    if (arg && arg->kind == ExprKind::kIdentifier) {
      const Net* net = FindNet(module, arg->ident);
      if (net && !net->array_dims.empty()) {
        return make_u32(static_cast<uint64_t>(net->array_dims.size()));
      }
    }
    return make_u32(1u);
  }
  if (expr.ident == "$left" || expr.ident == "$right" ||
      expr.ident == "$low" || expr.ident == "$high") {
    if (expr.call_args.size() != 1) {
      diagnostics->Add(Severity::kError,
                       expr.ident + " expects 1 argument");
      return nullptr;
    }
    const Expr* arg = expr.call_args[0].get();
    int msb = 0;
    int lsb = 0;
    bool ok = false;
    if (arg && arg->kind == ExprKind::kIdentifier) {
      if (ResolveArrayBounds(module, params, arg->ident, &msb, &lsb,
                             diagnostics, expr.ident)) {
        ok = true;
      } else if (ResolvePackedBounds(module, params, arg->ident, &msb, &lsb,
                                     diagnostics, expr.ident)) {
        ok = true;
      }
    }
    if (!ok) {
      return make_u32(0u);
    }
    int low = std::min(msb, lsb);
    int high = std::max(msb, lsb);
    if (expr.ident == "$left") {
      return make_u32(static_cast<uint64_t>(msb));
    }
    if (expr.ident == "$right") {
      return make_u32(static_cast<uint64_t>(lsb));
    }
    if (expr.ident == "$low") {
      return make_u32(static_cast<uint64_t>(low));
    }
    return make_u32(static_cast<uint64_t>(high));
  }
  if (expr.ident == "$random") {
    if (arg_clones.empty()) {
      return MakeNumberExprSignedWidth(0, 32);
    }
    auto seed = MakeRangeSelectExpr(std::move(arg_clones[0]), 31, 0);
    auto seed_signed = MakeUnaryExpr('S', std::move(seed));
    auto mul = MakeBinaryExpr(
        '*', std::move(seed_signed), MakeNumberExprSignedWidth(1103515245, 32));
    auto add =
        MakeBinaryExpr('+', std::move(mul), MakeNumberExprSignedWidth(12345, 32));
    return MakeUnaryExpr('S', std::move(add));
  }
  if (expr.ident == "$urandom") {
    if (arg_clones.empty()) {
      return make_u32(0u);
    }
    auto mul = MakeBinaryExpr(
        '*', std::move(arg_clones[0]), MakeNumberExprWidth(1664525u, 32));
    auto add =
        MakeBinaryExpr('+', std::move(mul), MakeNumberExprWidth(1013904223u, 32));
    return add;
  }
  if (expr.ident == "$urandom_range") {
    if (arg_clones.size() >= 1) {
      return std::move(arg_clones[0]);
    }
    return make_u32(0u);
  }
  if (expr.ident == "$realtime" || expr.ident == "$realtobits" ||
      expr.ident == "$bitstoreal" || expr.ident == "$rtoi" ||
      expr.ident == "$itor" || expr.ident == "$time" ||
      expr.ident == "$stime" || expr.ident == "$log10" ||
      expr.ident == "$ln" || expr.ident == "$exp" ||
      expr.ident == "$sqrt" || expr.ident == "$pow" ||
      expr.ident == "$floor" || expr.ident == "$ceil" ||
      expr.ident == "$sin" || expr.ident == "$cos" ||
      expr.ident == "$tan" || expr.ident == "$asin" ||
      expr.ident == "$acos" || expr.ident == "$atan" ||
      expr.ident == "$atan2" ||
      expr.ident == "$hypot" ||
      expr.ident == "$sinh" ||
      expr.ident == "$cosh" ||
      expr.ident == "$tanh" ||
      expr.ident == "$asinh" ||
      expr.ident == "$acosh" ||
      expr.ident == "$atanh") {
    auto call = std::make_unique<Expr>();
    call->kind = ExprKind::kCall;
    call->ident = expr.ident;
    call->call_args = std::move(arg_clones);
    if (expr.ident == "$realtime" || expr.ident == "$time" ||
        expr.ident == "$stime") {
      return TimeInUnits(std::move(call), module);
    }
    return call;
  }
  if (expr.ident == "$fopen" || expr.ident == "$fgetc" ||
      expr.ident == "$feof" || expr.ident == "$ftell" ||
      expr.ident == "$fseek" || expr.ident == "$ferror" ||
      expr.ident == "$ungetc" || expr.ident == "$fread" ||
      expr.ident == "$fgets" || expr.ident == "$fscanf" ||
      expr.ident == "$rewind" ||
      expr.ident == "$sscanf") {
    auto call = std::make_unique<Expr>();
    call->kind = ExprKind::kCall;
    call->ident = expr.ident;
    call->call_args = std::move(arg_clones);
    return call;
  }
  if (expr.ident == "$test$plusargs" || expr.ident == "$value$plusargs") {
    auto call = std::make_unique<Expr>();
    call->kind = ExprKind::kCall;
    call->ident = expr.ident;
    call->call_args = std::move(arg_clones);
    return call;
  }
  return make_zero();
}

bool CollectIndexChain(const Expr& expr, std::string* base_name,
                       std::vector<const Expr*>* indices) {
  if (expr.kind == ExprKind::kIndex) {
    if (!expr.base || !expr.index) {
      return false;
    }
    if (!CollectIndexChain(*expr.base, base_name, indices)) {
      return false;
    }
    indices->push_back(expr.index.get());
    return true;
  }
  if (expr.kind == ExprKind::kIdentifier) {
    *base_name = expr.ident;
    return true;
  }
  return false;
}

std::unique_ptr<Expr> BuildFlatIndexExpr(
    const std::vector<int>& dims,
    std::vector<std::unique_ptr<Expr>> indices) {
  if (indices.empty()) {
    return MakeNumberExpr(0);
  }
  std::unique_ptr<Expr> acc = std::move(indices[0]);
  for (size_t i = 1; i < indices.size(); ++i) {
    auto dim_expr = MakeNumberExpr(static_cast<uint64_t>(dims[i]));
    acc = MakeBinaryExpr(
        '+', MakeBinaryExpr('*', std::move(acc), std::move(dim_expr)),
        std::move(indices[i]));
  }
  // Ensure unsized literals don't collapse index math to tiny widths.
  ForceUnsizedWidth(acc.get(), 32);
  return acc;
}

bool ResolveSelectIndices(const Expr& expr, const ParamBindings& params,
                          int* msb_out, int* lsb_out, Diagnostics* diagnostics,
                          const std::string& context) {
  int64_t msb = expr.msb;
  int64_t lsb = expr.lsb;
  if (expr.msb_expr) {
    if (!EvalConstExprValue(*expr.msb_expr, params, &msb, diagnostics,
                            context + " msb")) {
      return false;
    }
  }
  if (expr.has_range) {
    if (expr.lsb_expr) {
      if (!EvalConstExprValue(*expr.lsb_expr, params, &lsb, diagnostics,
                              context + " lsb")) {
        return false;
      }
    }
  } else {
    lsb = msb;
  }
  *msb_out = static_cast<int>(msb);
  *lsb_out = static_cast<int>(lsb);
  return true;
}

bool ResolveRepeatCount(const Expr& expr, const ParamBindings& params,
                        int* repeat_out, Diagnostics* diagnostics,
                        const std::string& context) {
  int64_t repeat = expr.repeat;
  if (expr.repeat_expr) {
    if (!EvalConstExprValue(*expr.repeat_expr, params, &repeat, diagnostics,
                            context + " repeat")) {
      return false;
    }
  }
  if (repeat < 0 || repeat > 0x7FFFFFFF) {
    diagnostics->Add(Severity::kError,
                     "invalid replication count in " + context);
    return false;
  }
  *repeat_out = static_cast<int>(repeat);
  return true;
}

std::unique_ptr<Expr> CloneExprWithParams(
    const Expr& expr,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module* module,
    Diagnostics* diagnostics, const BindingMap* bindings) {
  return CloneExprWithParamsImpl(expr, rename, params, module, diagnostics,
                                 bindings, 0);
}

std::unique_ptr<Expr> CloneExprWithParamsImpl(
    const Expr& expr,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module* module,
    Diagnostics* diagnostics, const BindingMap* bindings, int inline_depth) {
  if (expr.kind == ExprKind::kIdentifier) {
    if (bindings) {
      auto it = bindings->find(expr.ident);
      if (it != bindings->end()) {
        return gpga::CloneExpr(*it->second);
      }
    }
    auto it = params.exprs.find(expr.ident);
    if (it != params.exprs.end()) {
      return gpga::CloneExpr(*it->second);
    }
    auto out = std::make_unique<Expr>();
    out->kind = ExprKind::kIdentifier;
    out->ident = rename(expr.ident);
    return out;
  }
  if (expr.kind == ExprKind::kCall) {
    if (expr.ident == "$gpga_part") {
      Expr known;
      known.kind = ExprKind::kCall;
      auto value = CloneExprWithParamsImpl(*expr.call_args[0], rename, params,
                                           module, diagnostics, bindings,
                                           inline_depth);
      if (!value) {
        return nullptr;
      }
      known.call_args.push_back(std::move(value));
      known.call_args.push_back(gpga::CloneExpr(*expr.call_args[1]));
      for (size_t i = 2; i < expr.call_args.size(); ++i) {
        int64_t width = 0;
        if (!EvalConstExprWithParams(*expr.call_args[i], params, &width,
                                     diagnostics, "width of a target")) {
          return nullptr;
        }
        known.call_args.push_back(MakeNumberExprSignedWidth(width, 32));
      }
      return TargetPart(known);
    }
    if (expr.ident == "$time") {
      auto out = std::make_unique<Expr>();
      out->kind = ExprKind::kCall;
      out->ident = expr.ident;
      out->call_args.reserve(expr.call_args.size());
      for (const auto& arg : expr.call_args) {
        auto cloned = CloneExprWithParamsImpl(*arg, rename, params, module,
                                              diagnostics, bindings,
                                              inline_depth);
        if (!cloned) {
          return nullptr;
        }
        out->call_args.push_back(std::move(cloned));
      }
      return module ? TimeInUnits(std::move(out), *module) : std::move(out);
    }
    if (!expr.ident.empty() && expr.ident.front() == '$') {
        if (!module) {
          if (expr.ident == "$fopen" || expr.ident == "$fgetc" ||
              expr.ident == "$feof" || expr.ident == "$ftell" ||
              expr.ident == "$fseek" || expr.ident == "$ferror" ||
              expr.ident == "$ungetc" || expr.ident == "$fread" ||
              expr.ident == "$fgets" || expr.ident == "$fscanf" ||
              expr.ident == "$rewind" ||
              expr.ident == "$sscanf") {
          auto out = std::make_unique<Expr>();
          out->kind = ExprKind::kCall;
          out->ident = expr.ident;
          out->call_args.reserve(expr.call_args.size());
          for (const auto& arg : expr.call_args) {
            auto cloned = CloneExprWithParamsImpl(
                *arg, rename, params, module, diagnostics, bindings,
                inline_depth);
            if (!cloned) {
              return nullptr;
            }
            out->call_args.push_back(std::move(cloned));
          }
          return out;
        }
        return MakeNumberExprWidth(0u, 32);
      }
      return LowerSystemFunctionCall(expr, rename, params, *module, diagnostics,
                                     bindings, inline_depth);
    }
    if (!module) {
      diagnostics->Add(Severity::kError,
                       "function call requires module context");
      return nullptr;
    }
    const Function* func = FindFunction(*module, expr.ident);
    if (!func) {
      diagnostics->Add(Severity::kError,
                       "unknown function '" + expr.ident + "'");
      return nullptr;
    }
    if (expr.call_args.size() != func->args.size()) {
      diagnostics->Add(Severity::kError,
                       "function '" + expr.ident + "' expects " +
                           std::to_string(func->args.size()) +
                           " argument(s)");
      return nullptr;
    }
    std::vector<std::unique_ptr<Expr>> arg_clones;
    BindingMap arg_bindings;
    arg_clones.reserve(expr.call_args.size());
    for (size_t i = 0; i < expr.call_args.size(); ++i) {
      auto cloned = CloneExprWithParamsImpl(*expr.call_args[i], rename, params,
                                            module, diagnostics, bindings,
                                            inline_depth);
      if (!cloned) {
        return nullptr;
      }
      const std::string& arg_name = func->args[i].name;
      arg_bindings[arg_name] = cloned.get();
      arg_clones.push_back(std::move(cloned));
    }
    if (func->body_expr) {
      int width = func->width;
      if (!ResolveRangeWidth(func->width, func->msb_expr, func->lsb_expr,
                             params, *module, &width, diagnostics,
                             "function '" + func->name + "'")) {
        return nullptr;
      }
      std::vector<std::unique_ptr<Expr>> casts;
      for (size_t i = 0; i < func->args.size(); ++i) {
        if (!func->args[i].is_real) {
          const FunctionArg& arg = func->args[i];
          int arg_width = arg.width;
          if (!ResolveRangeWidth(arg.width, arg.msb_expr, arg.lsb_expr, params,
                                 *module, &arg_width, diagnostics,
                                 "argument '" + arg.name + "'")) {
            return nullptr;
          }
          casts.push_back(MakeCastExpr(gpga::CloneExpr(*arg_clones[i]),
                                       arg_width, arg.is_signed));
          arg_bindings[func->args[i].name] = casts.back().get();
        }
      }
      auto body = CloneExprWithParamsImpl(*func->body_expr, rename, params,
                                          module, diagnostics, &arg_bindings,
                                          inline_depth);
      if (!body || func->is_real) {
        return body;
      }
      return MakeCastExpr(std::move(body), width, func->is_signed);
    }
    std::vector<int64_t> arg_values;
    bool all_const = !UsesReal(*func);
    arg_values.reserve(arg_clones.size());
    for (const auto& arg : arg_clones) {
      int64_t value = 0;
      if (!TryEvalConstExprWithParams(*arg, params, &value)) {
        all_const = false;
        break;
      }
      arg_values.push_back(value);
    }
    if (all_const) {
      int64_t result = 0;
      std::unordered_set<std::string> call_stack;
      if (EvalConstFunction(*func, *module, params, arg_values, &result,
                            diagnostics, &call_stack)) {
        if (func->is_signed) {
          return MakeNumberExprSignedWidth(result, func->width);
        }
        auto number =
            MakeNumberExprWidth(static_cast<uint64_t>(result), func->width);
        number->has_base = true;  // without one it would be signed
        return number;
      }
      return nullptr;
    }
    auto inlined = InlineFunctionExpr(*func, std::move(arg_clones), rename,
                                      params, *module, diagnostics,
                                      inline_depth + 1);
    if (!inlined) {
      return nullptr;
    }
    return inlined;
  }

  auto out = std::make_unique<Expr>();
  out->kind = expr.kind;
  out->ident = expr.ident;
  out->string_value = expr.string_value;
  out->number = expr.number;
  out->value_bits = expr.value_bits;
  out->x_bits = expr.x_bits;
  out->z_bits = expr.z_bits;
  out->number_width = expr.number_width;
  out->has_width = expr.has_width;
  out->has_base = expr.has_base;
  out->base_char = expr.base_char;
  out->is_signed = expr.is_signed;
  out->is_real_literal = expr.is_real_literal;
  out->is_unsized = expr.is_unsized;
  out->op = expr.op;
  out->unary_op = expr.unary_op;

  if (expr.kind == ExprKind::kNumber || expr.kind == ExprKind::kString) {
    return out;
  }
  if (expr.kind == ExprKind::kUnary) {
    out->operand = CloneExprWithParamsImpl(*expr.operand, rename, params,
                                           module, diagnostics, bindings,
                                           inline_depth);
    if (!out->operand) {
      return nullptr;
    }
    return out;
  }
  if (expr.kind == ExprKind::kBinary) {
    out->lhs = CloneExprWithParamsImpl(*expr.lhs, rename, params, module,
                                       diagnostics, bindings, inline_depth);
    out->rhs = CloneExprWithParamsImpl(*expr.rhs, rename, params, module,
                                       diagnostics, bindings, inline_depth);
    if (!out->lhs || !out->rhs) {
      return nullptr;
    }
    return out;
  }
  if (expr.kind == ExprKind::kTernary) {
    out->condition =
        CloneExprWithParamsImpl(*expr.condition, rename, params, module,
                                diagnostics, bindings, inline_depth);
    out->then_expr =
        CloneExprWithParamsImpl(*expr.then_expr, rename, params, module,
                                diagnostics, bindings, inline_depth);
    out->else_expr =
        CloneExprWithParamsImpl(*expr.else_expr, rename, params, module,
                                diagnostics, bindings, inline_depth);
    if (!out->condition || !out->then_expr || !out->else_expr) {
      return nullptr;
    }
    return out;
  }
  if (expr.kind == ExprKind::kSelect) {
    out->base = CloneExprWithParamsImpl(*expr.base, rename, params, module,
                                        diagnostics, bindings, inline_depth);
    if (!out->base) {
      return nullptr;
    }
    out->has_range = expr.has_range;
    out->indexed_range = expr.indexed_range;
    out->indexed_desc = expr.indexed_desc;
    out->indexed_width = expr.indexed_width;
    if (expr.msb_expr) {
      out->msb_expr = CloneExprWithParamsImpl(*expr.msb_expr, rename, params,
                                              module, diagnostics, bindings,
                                              inline_depth);
      if (!out->msb_expr) {
        return nullptr;
      }
    }
    if (expr.lsb_expr) {
      out->lsb_expr = CloneExprWithParamsImpl(*expr.lsb_expr, rename, params,
                                              module, diagnostics, bindings,
                                              inline_depth);
      if (!out->lsb_expr) {
        return nullptr;
      }
    }
    if (!expr.indexed_range) {
      int msb = 0;
      int lsb = 0;
      if (!ResolveSelectIndices(expr, params, &msb, &lsb, diagnostics,
                                "select")) {
        return nullptr;
      }
      out->msb = msb;
      out->lsb = lsb;
    } else if (out->msb_expr && out->lsb_expr) {
      int64_t msb = 0;
      int64_t lsb = 0;
      if (TryEvalConstExprWithParams(*out->msb_expr, params, &msb) &&
          TryEvalConstExprWithParams(*out->lsb_expr, params, &lsb)) {
        out->msb = static_cast<int>(msb);
        out->lsb = static_cast<int>(lsb);
      }
    }
    return out;
  }
  if (expr.kind == ExprKind::kIndex) {
    if (module) {
      std::string base_name;
      std::vector<const Expr*> indices;
      if (CollectIndexChain(expr, &base_name, &indices)) {
        const Net* net = FindNet(*module, base_name);
        if (net && !net->array_dims.empty()) {
          std::vector<int> dims;
          if (!ResolveArrayDims(*net, params, *module, &dims, diagnostics,
                                "array '" + base_name + "'")) {
            return nullptr;
          }
          if (indices.size() == dims.size()) {
            std::vector<std::unique_ptr<Expr>> cloned_indices;
            cloned_indices.reserve(indices.size());
            for (const auto* index_expr : indices) {
              auto cloned =
                  CloneExprWithParamsImpl(*index_expr, rename, params, module,
                                          diagnostics, bindings, inline_depth);
              if (!cloned) {
                return nullptr;
              }
              cloned_indices.push_back(std::move(cloned));
            }
            auto flat_index =
                BuildFlatIndexExpr(dims, std::move(cloned_indices));
            auto base_ident = std::make_unique<Expr>();
            base_ident->kind = ExprKind::kIdentifier;
            base_ident->ident = rename(base_name);
            out->base = std::move(base_ident);
            out->index = std::move(flat_index);
            return out;
          }
          if (indices.size() == dims.size() + 1) {
            std::vector<std::unique_ptr<Expr>> cloned_indices;
            cloned_indices.reserve(dims.size());
            for (size_t i = 0; i < dims.size(); ++i) {
              auto cloned =
                  CloneExprWithParamsImpl(*indices[i], rename, params, module,
                                          diagnostics, bindings, inline_depth);
              if (!cloned) {
                return nullptr;
              }
              cloned_indices.push_back(std::move(cloned));
            }
            auto flat_index =
                BuildFlatIndexExpr(dims, std::move(cloned_indices));
            auto base_ident = std::make_unique<Expr>();
            base_ident->kind = ExprKind::kIdentifier;
            base_ident->ident = rename(base_name);
            auto array_index = std::make_unique<Expr>();
            array_index->kind = ExprKind::kIndex;
            array_index->base = std::move(base_ident);
            array_index->index = std::move(flat_index);
            auto bit_index =
                CloneExprWithParamsImpl(*indices.back(), rename, params, module,
                                        diagnostics, bindings, inline_depth);
            if (!bit_index) {
              return nullptr;
            }
            out->base = std::move(array_index);
            out->index = std::move(bit_index);
            return out;
          }
          {
            diagnostics->Add(
                Severity::kError,
                "array '" + base_name +
                    "' requires " + std::to_string(dims.size()) +
                    " index(es) in v0");
            return nullptr;
          }
        }
      }
    }
    out->base = CloneExprWithParamsImpl(*expr.base, rename, params, module,
                                        diagnostics, bindings, inline_depth);
    out->index = CloneExprWithParamsImpl(*expr.index, rename, params, module,
                                         diagnostics, bindings, inline_depth);
    if (!out->base || !out->index) {
      return nullptr;
    }
    return out;
  }
  if (expr.kind == ExprKind::kConcat) {
    int repeat = 1;
    if (!ResolveRepeatCount(expr, params, &repeat, diagnostics, "concat")) {
      return nullptr;
    }
    out->repeat = repeat;
    for (const auto& element : expr.elements) {
      auto cloned =
          CloneExprWithParamsImpl(*element, rename, params, module, diagnostics,
                                  bindings, inline_depth);
      if (!cloned) {
        return nullptr;
      }
      out->elements.push_back(std::move(cloned));
    }
    return out;
  }
  return out;
}

/// `timescale unit / precision, as powers of ten of a second.
struct TimeScale {
  int unit = -9;
  int precision = -9;
};

TimeScale ParseTimeScale(const std::string& text) {
  auto power = [](std::string part) {
    part.erase(std::remove_if(part.begin(), part.end(),
                              [](unsigned char c) { return std::isspace(c); }),
               part.end());
    int exponent = 0;
    size_t i = 0;
    for (; i < part.size() && std::isdigit(static_cast<unsigned char>(part[i]));
         ++i) {
      exponent += part[i] == '0' ? 1 : 0;
    }
    const std::string unit = part.substr(i);
    const std::pair<const char*, int> units[] = {
        {"s", 0}, {"ms", -3}, {"us", -6}, {"ns", -9}, {"ps", -12}, {"fs", -15}};
    for (const auto& known : units) {
      if (unit == known.first) {
        return exponent + known.second;
      }
    }
    return -9;
  };
  TimeScale scale;
  const size_t slash = text.find('/');
  scale.unit = power(text.substr(0, slash));
  scale.precision =
      slash == std::string::npos ? scale.unit : power(text.substr(slash + 1));
  scale.precision = std::min(scale.precision, scale.unit);
  return scale;
}

/// One tick of the simulation: the finest precision in the design.
int g_tick = -9;

uint64_t PowerOfTen(int exponent) {
  uint64_t value = 1u;
  for (; exponent > 0; --exponent) {
    value *= 10u;
  }
  return value;
}

/// Ticks in one unit of the module.
uint64_t TicksPerUnit(const Module& module) {
  return PowerOfTen(ParseTimeScale(module.timescale).unit - g_tick);
}

std::string TimeScaleName(int exponent) {
  static const char* const kUnits[] = {"fs", "ps", "ns", "us", "ms", "s"};
  const int above = exponent + 15;
  return std::to_string(PowerOfTen(above % 3)) + kUnits[std::min(5, above / 3)];
}

/// The precision of every module below `module`.
void FindTick(const Program& program, const Module& module,
              std::unordered_set<std::string>* seen, int* tick) {
  if (!seen->insert(module.name).second) {
    return;
  }
  *tick = std::min(*tick, ParseTimeScale(module.timescale).precision);
  for (const auto& instance : module.instances) {
    if (const Module* inner = FindModule(program, instance.module_name)) {
      FindTick(program, *inner, seen, tick);
    }
  }
}

std::unique_ptr<Expr> MakeRealExpr(double value) {
  auto literal = std::make_unique<Expr>();
  literal->kind = ExprKind::kNumber;
  literal->is_real_literal = true;
  std::memcpy(&literal->value_bits, &value, sizeof(value));
  literal->number = literal->value_bits;
  return literal;
}

std::unique_ptr<Expr> MakeCall(const char* name, std::unique_ptr<Expr> arg) {
  auto call = std::make_unique<Expr>();
  call->kind = ExprKind::kCall;
  call->ident = name;
  call->call_args.push_back(std::move(arg));
  return call;
}

bool IsRealCall(const std::string& ident) {
  static const std::unordered_set<std::string> kRealCalls = {
      "realtime", "itor", "bitstoreal", "log10", "ln", "exp", "sqrt", "pow",
      "floor", "ceil", "sin", "cos", "tan", "asin", "acos", "atan", "atan2",
      "hypot", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh"};
  const bool dollar = !ident.empty() && ident[0] == '$';
  return kRealCalls.count(dollar ? ident.substr(1) : ident) > 0;
}

bool IsRealIn(const Expr& expr, const Module& flat) {
  switch (expr.kind) {
    case ExprKind::kIdentifier:
      return SignalIsReal(flat, expr.ident);
    case ExprKind::kNumber:
      return expr.is_real_literal;
    case ExprKind::kUnary:
      return (expr.unary_op == '+' || expr.unary_op == '-') && expr.operand &&
             IsRealIn(*expr.operand, flat);
    case ExprKind::kBinary:
      return expr.op != 0 && std::strchr("+-*/p", expr.op) != nullptr &&
             ((expr.lhs && IsRealIn(*expr.lhs, flat)) ||
              (expr.rhs && IsRealIn(*expr.rhs, flat)));
    case ExprKind::kTernary:
      return (expr.then_expr && IsRealIn(*expr.then_expr, flat)) ||
             (expr.else_expr && IsRealIn(*expr.else_expr, flat));
    case ExprKind::kIndex:
      return expr.base && expr.base->kind == ExprKind::kIdentifier &&
             SignalIsReal(flat, expr.base->ident);
    case ExprKind::kCall:
      return IsRealCall(expr.ident);
    default:
      return false;
  }
}

/// A delay of the module in ticks: rounded to the module's precision.
std::unique_ptr<Expr> DelayInTicks(std::unique_ptr<Expr> delay,
                                   const Module& source, const Module& flat) {
  if (!delay) {
    return delay;
  }
  const TimeScale scale = ParseTimeScale(source.timescale);
  const uint64_t steps = PowerOfTen(scale.unit - scale.precision);
  const uint64_t ticks = PowerOfTen(scale.precision - g_tick);
  if (IsRealIn(*delay, flat)) {
    if (delay->kind == ExprKind::kNumber) {
      double value = 0.0;
      std::memcpy(&value, &delay->value_bits, sizeof(value));
      const double rounded = std::max(0.0, std::round(value * steps));
      return MakeNumberExprWidth(static_cast<uint64_t>(rounded) * ticks, 64);
    }
    auto value = MakeBinaryExpr(
        '+',
        MakeBinaryExpr('*', std::move(delay),
                       MakeRealExpr(static_cast<double>(steps))),
        MakeRealExpr(std::nextafter(0.5, 0.0)));
    auto whole = std::make_unique<Expr>();
    whole->kind = ExprKind::kConcat;
    whole->elements.push_back(MakeCall(
        "$rtoi",
        MakeCall("$floor", MakeBinaryExpr('/', gpga::CloneExpr(*value),
                                          MakeRealExpr(4294967296.0)))));
    whole->elements.push_back(MakeCall("$rtoi", std::move(value)));
    delay = std::move(whole);
    return ticks == 1u ? std::move(delay)
                       : MakeBinaryExpr('*', std::move(delay),
                                        MakeNumberExprWidth(ticks, 64));
  }
  if (steps * ticks == 1u) {
    return delay;
  }
  return SimplifyExpr(MakeBinaryExpr('*', std::move(delay),
                                     MakeNumberExprWidth(steps * ticks, 64)),
                      flat);
}

/// $time, $stime and $realtime count ticks; the module wants its own unit.
std::unique_ptr<Expr> TimeInUnits(std::unique_ptr<Expr> time,
                                  const Module& source) {
  const uint64_t ticks = TicksPerUnit(source);
  if (ticks == 1u) {
    return time;
  }
  if (time->ident == "$realtime") {
    return MakeBinaryExpr('/', std::move(time),
                          MakeRealExpr(static_cast<double>(ticks)));
  }
  const bool is_short = time->ident == "$stime";
  time->ident = "$time";
  auto units = MakeBinaryExpr(
      '/',
      MakeBinaryExpr('+', std::move(time), MakeNumberExprWidth(ticks / 2u, 64)),
      MakeNumberExprWidth(ticks, 64));
  if (is_short) {
    units = MakeBinaryExpr('&', std::move(units),
                           MakeNumberExprWidth(0xFFFFFFFFu, 64));
  }
  return units;
}

/// "%t" takes a time in the module's unit; the host counts in ticks.
void TimesToTicks(std::vector<std::unique_ptr<Expr>>* args,
                  const Module& source, const Module& flat) {
  const uint64_t ticks = TicksPerUnit(source);
  if (ticks == 1u) {
    return;
  }
  std::string asked;
  for (auto& arg : *args) {
    if (!arg) {
      continue;
    }
    if (!asked.empty()) {
      if (asked.front() == 't') {
        arg = IsRealIn(*arg, flat)
                  ? MakeBinaryExpr('*', std::move(arg),
                                   MakeRealExpr(static_cast<double>(ticks)))
                  : MakeBinaryExpr('*', std::move(arg),
                                   MakeNumberExprWidth(ticks, 64));
      }
      asked.erase(0, 1);
      continue;
    }
    if (arg->kind != ExprKind::kString) {
      continue;
    }
    const std::string& text = arg->string_value;
    for (size_t i = 0; i < text.size(); ++i) {
      if (text[i] != '%') {
        continue;
      }
      do {
        ++i;
      } while (i < text.size() &&
               (std::isdigit(static_cast<unsigned char>(text[i])) != 0 ||
                text[i] == '.' || text[i] == '-'));
      if (i < text.size() && text[i] != '%' && text[i] != 'm' &&
          text[i] != 'M') {
        asked += static_cast<char>(
            std::tolower(static_cast<unsigned char>(text[i])));
      }
    }
  }
}

/// "$gpga_part(value, number, widths...)" with known widths: the bits that part
/// number `number` of a concatenation gets when `value` is assigned to it.
std::unique_ptr<Expr> TargetPart(const Expr& call) {
  const size_t index = static_cast<size_t>(call.call_args[1]->number);
  int total = 0;
  int below = 0;
  int width = 1;
  for (size_t i = 2; i < call.call_args.size(); ++i) {
    const int bits = static_cast<int>(call.call_args[i]->number);
    total += bits;
    if (i - 2u == index) {
      width = bits;
    } else if (i - 2u > index) {
      below += bits;
    }
  }
  auto part = MakeRangeSelectExpr(
      MakeCastExpr(gpga::CloneExpr(*call.call_args[0]), total, false),
      below + width - 1, below);
  if (width == 1) {
    part->has_range = false;
  }
  return part;
}

bool SignalSigned(const Module& module, const std::string& name) {
  for (const auto& net : module.nets) {
    if (net.name == name) {
      return net.is_signed;
    }
  }
  for (const auto& port : module.ports) {
    if (port.name == name) {
      return port.is_signed;
    }
  }
  return false;
}

/// The values that the variable of a for loop takes, the last one (with which
/// the loop ends) included. False: not known here, or too many to write out.
bool CountRounds(const Statement& loop,
                 const std::function<std::string(const std::string&)>& rename,
                 const ParamBindings& params, const Module& flat_module,
                 std::vector<int64_t>* rounds) {
  if (loop.for_step_lhs != loop.for_init_lhs) {
    return false;
  }
  std::function<size_t(const std::vector<Statement>&)> size =
      [&](const std::vector<Statement>& body) {
        size_t count = body.size();
        for (const auto& stmt : body) {
          for (const auto* inner :
               {&stmt.for_body, &stmt.then_branch, &stmt.else_branch,
                &stmt.block, &stmt.default_branch}) {
            count += size(*inner);
          }
          for (const auto& item : stmt.case_items) {
            count += size(item.body);
          }
        }
        return count;
      };
  constexpr size_t kMostStatements = 16384;
  const size_t most = kMostStatements / std::max<size_t>(1u, size(loop.for_body));
  const std::string variable = rename(loop.for_init_lhs);
  const int width = SignalWidth(flat_module, variable);
  const bool is_signed = SignalSigned(flat_module, variable);
  auto fit = [&](int64_t value) -> int64_t {
    if (width >= 64 || width <= 0) {
      return value;
    }
    const uint64_t bits = static_cast<uint64_t>(value) & MaskForWidth64(width);
    if (is_signed && ((bits >> (width - 1)) & 1u) != 0u) {
      return static_cast<int64_t>(bits | ~MaskForWidth64(width));
    }
    return static_cast<int64_t>(bits);
  };
  ParamBindings round = CloneParamBindings(params);
  int64_t value = 0;
  if (!TryEvalConstExprWithParams(*loop.for_init_rhs, round, &value)) {
    return false;
  }
  while (rounds->size() <= most) {
    value = fit(value);
    rounds->push_back(value);
    round.values[loop.for_init_lhs] = value;
    round.exprs[loop.for_init_lhs] = MakeNumberExprSignedWidth(value, width);
    round.exprs[loop.for_init_lhs]->is_signed = is_signed;
    int64_t go_on = 0;
    if (!TryEvalConstExprWithParams(*loop.for_condition, round, &go_on)) {
      return false;
    }
    if (go_on == 0) {
      return true;
    }
    if (!TryEvalConstExprWithParams(*loop.for_step_rhs, round, &value)) {
      return false;
    }
  }
  return false;
}

bool CloneStatement(
    const Statement& statement,
    const std::function<std::string(const std::string&)>& rename,
    const ParamBindings& params, const Module& source_module,
    const Module& flat_module, Statement* out, Diagnostics* diagnostics) {
  out->kind = statement.kind;
  out->block_label = statement.block_label.empty()
                         ? std::string()
                         : rename(statement.block_label);
  out->is_procedural = statement.is_procedural;
  out->holds_value = statement.holds_value;
  if (statement.kind == StatementKind::kAssign ||
      statement.kind == StatementKind::kForce ||
      statement.kind == StatementKind::kRelease) {
    out->assign.lhs = rename(statement.assign.lhs);
    out->assign.lhs_has_range = statement.assign.lhs_has_range;
    out->assign.lhs_indexed_range = statement.assign.lhs_indexed_range;
    out->assign.lhs_indexed_desc = statement.assign.lhs_indexed_desc;
    out->assign.lhs_indexed_width = statement.assign.lhs_indexed_width;
    out->assign.lhs_msb = statement.assign.lhs_msb;
    out->assign.lhs_lsb = statement.assign.lhs_lsb;
    if (!statement.assign.lhs_indices.empty()) {
      const Net* net = FindNet(source_module, statement.assign.lhs);
      if (!net || net->array_dims.empty()) {
        diagnostics->Add(Severity::kError,
                         "indexed assignment target is not an array");
        return false;
      }
      std::vector<int> dims;
      if (!ResolveArrayDims(*net, params, source_module, &dims, diagnostics,
                            "array '" + statement.assign.lhs + "'")) {
        return false;
      }
      const size_t dims_count = dims.size();
      const size_t index_count = statement.assign.lhs_indices.size();
      if (index_count != dims_count && index_count != dims_count + 1) {
        diagnostics->Add(Severity::kError,
                         "array '" + statement.assign.lhs + "' requires " +
                             std::to_string(dims.size()) +
                             " index(es) in v0");
        return false;
      }
      std::vector<std::unique_ptr<Expr>> cloned_indices;
      cloned_indices.reserve(dims_count);
      for (size_t i = 0; i < dims_count; ++i) {
        const auto& index_expr = statement.assign.lhs_indices[i];
        auto cloned = CloneExprWithParams(*index_expr, rename, params,
                                          &source_module, diagnostics, nullptr);
        if (!cloned) {
          return false;
        }
        cloned_indices.push_back(std::move(cloned));
      }
      out->assign.lhs_index =
          SimplifyExpr(BuildFlatIndexExpr(dims, std::move(cloned_indices)),
                       flat_module);
      if (index_count == dims_count + 1) {
        const auto& bit_expr = statement.assign.lhs_indices.back();
        auto cloned_bit = CloneExprWithParams(*bit_expr, rename, params,
                                              &source_module, diagnostics,
                                              nullptr);
        if (!cloned_bit) {
          return false;
        }
        cloned_bit = SimplifyExpr(std::move(cloned_bit), flat_module);
        out->assign.lhs_has_range = true;
        out->assign.lhs_msb_expr = std::move(cloned_bit);
        int64_t bit_value = 0;
        if (out->assign.lhs_msb_expr &&
            TryEvalConstExprWithParams(*out->assign.lhs_msb_expr, params,
                                       &bit_value)) {
          out->assign.lhs_msb = static_cast<int>(bit_value);
          out->assign.lhs_lsb = static_cast<int>(bit_value);
        }
      }
    } else if (statement.assign.lhs_index) {
      out->assign.lhs_index =
          CloneExprWithParams(*statement.assign.lhs_index, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->assign.lhs_index) {
        return false;
      }
      out->assign.lhs_index =
          SimplifyExpr(std::move(out->assign.lhs_index), flat_module);
    }
    if (statement.assign.lhs_msb_expr) {
      out->assign.lhs_msb_expr =
          CloneExprWithParams(*statement.assign.lhs_msb_expr, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->assign.lhs_msb_expr) {
        return false;
      }
      out->assign.lhs_msb_expr =
          SimplifyExpr(std::move(out->assign.lhs_msb_expr), flat_module);
    }
    if (statement.assign.lhs_lsb_expr) {
      out->assign.lhs_lsb_expr =
          CloneExprWithParams(*statement.assign.lhs_lsb_expr, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->assign.lhs_lsb_expr) {
        return false;
      }
      out->assign.lhs_lsb_expr =
          SimplifyExpr(std::move(out->assign.lhs_lsb_expr), flat_module);
    }
    if (out->assign.lhs_has_range && !out->assign.lhs_indexed_range) {
      int64_t msb = 0;
      int64_t lsb = 0;
      if (!out->assign.lhs_msb_expr) {
        diagnostics->Add(Severity::kError,
                         "part-select assignment indices must be constant in v0 for '" +
                             statement.assign.lhs + "'");
        return false;
      }
      if (!out->assign.lhs_lsb_expr) {
        if (TryEvalConstExprWithParams(*out->assign.lhs_msb_expr, params,
                                       &msb)) {
          out->assign.lhs_msb = static_cast<int>(msb);
          out->assign.lhs_lsb = static_cast<int>(msb);
        } else {
          // One bit whose place is only known when it runs: x[bit +: 1].
          out->assign.lhs_indexed_range = true;
          out->assign.lhs_indexed_width = 1;
          out->assign.lhs_lsb_expr = std::move(out->assign.lhs_msb_expr);
        }
      } else {
        if (!TryEvalConstExprWithParams(*out->assign.lhs_msb_expr, params,
                                        &msb) ||
            !TryEvalConstExprWithParams(*out->assign.lhs_lsb_expr, params,
                                        &lsb)) {
          diagnostics->Add(Severity::kError,
                           "part-select assignment indices must be constant in v0 for '" +
                               statement.assign.lhs + "'");
          return false;
        }
        out->assign.lhs_msb = static_cast<int>(msb);
        out->assign.lhs_lsb = static_cast<int>(lsb);
      }
    }
    if (statement.assign.rhs) {
      out->assign.rhs =
          CloneExprWithParams(*statement.assign.rhs, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->assign.rhs) {
        return false;
      }
      out->assign.rhs = SimplifyExpr(std::move(out->assign.rhs), flat_module);
    } else {
      out->assign.rhs = nullptr;
    }
    if (statement.assign.delay) {
      out->assign.delay =
          CloneExprWithParams(*statement.assign.delay, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->assign.delay) {
        return false;
      }
      out->assign.delay = DelayInTicks(
          SimplifyExpr(std::move(out->assign.delay), flat_module),
          source_module, flat_module);
    } else {
      out->assign.delay = nullptr;
    }
    out->assign.nonblocking = statement.assign.nonblocking;
    if (statement.kind == StatementKind::kForce) {
      out->force_target = rename(statement.force_target);
    }
    if (statement.kind == StatementKind::kRelease) {
      out->release_target = rename(statement.release_target);
    }
    return true;
  }
  if (statement.kind == StatementKind::kIf) {
    if (statement.condition) {
      out->condition =
          CloneExprWithParams(*statement.condition, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->condition) {
        return false;
      }
    }
    for (const auto& stmt : statement.then_branch) {
      Statement cloned;
      if (!CloneStatement(stmt, rename, params, source_module, flat_module,
                          &cloned, diagnostics)) {
        return false;
      }
      out->then_branch.push_back(std::move(cloned));
    }
    for (const auto& stmt : statement.else_branch) {
      Statement cloned;
      if (!CloneStatement(stmt, rename, params, source_module, flat_module,
                          &cloned, diagnostics)) {
        return false;
      }
      out->else_branch.push_back(std::move(cloned));
    }
    return true;
  }
  if (statement.kind == StatementKind::kBlock) {
    return CloneStatementList(statement.block, rename, params, source_module,
                              flat_module, &out->block, diagnostics);
  }
  if (statement.kind == StatementKind::kCase) {
    out->case_kind = statement.case_kind;
    out->case_expr =
        CloneExprWithParams(*statement.case_expr, rename, params,
                            &source_module, diagnostics, nullptr);
    if (!out->case_expr) {
      return false;
    }
    for (const auto& item : statement.case_items) {
      CaseItem cloned_item;
      for (const auto& label : item.labels) {
        auto cloned_label =
            CloneExprWithParams(*label, rename, params, &source_module,
                                diagnostics, nullptr);
        if (!cloned_label) {
          return false;
        }
        cloned_item.labels.push_back(std::move(cloned_label));
      }
      for (const auto& stmt : item.body) {
        Statement cloned_stmt;
        if (!CloneStatement(stmt, rename, params, source_module, flat_module,
                            &cloned_stmt, diagnostics)) {
          return false;
        }
        cloned_item.body.push_back(std::move(cloned_stmt));
      }
      out->case_items.push_back(std::move(cloned_item));
    }
    for (const auto& stmt : statement.default_branch) {
      Statement cloned_stmt;
      if (!CloneStatement(stmt, rename, params, source_module, flat_module,
                          &cloned_stmt, diagnostics)) {
        return false;
      }
      out->default_branch.push_back(std::move(cloned_stmt));
    }
    return true;
  }
  if (statement.kind == StatementKind::kFor) {
    out->kind = StatementKind::kBlock;
    if (!statement.for_init_rhs || !statement.for_condition ||
        !statement.for_step_rhs) {
      diagnostics->Add(Severity::kError, "malformed for-loop");
      return false;
    }
    std::vector<int64_t> rounds;
    if (CountRounds(statement, rename, params, flat_module, &rounds)) {
      const std::string variable = rename(statement.for_init_lhs);
      const int width = SignalWidth(flat_module, variable);
      const bool is_signed = SignalSigned(flat_module, variable);
      auto constant = [&](int64_t value) {
        auto number = MakeNumberExprSignedWidth(value, width);
        number->is_signed = is_signed;
        return number;
      };
      for (size_t i = 0; i < rounds.size(); ++i) {
        const int64_t current = rounds[i];
        if (i + 1u == rounds.size()) {
          Statement exit;
          exit.kind = StatementKind::kAssign;
          exit.assign.lhs = variable;
          exit.assign.rhs = constant(current);
          exit.assign.nonblocking = false;
          exit.assign.is_loop_exit = true;
          out->block.push_back(std::move(exit));
          break;
        }
        ParamBindings round = CloneParamBindings(params);
        round.values[statement.for_init_lhs] = current;
        round.exprs[statement.for_init_lhs] = constant(current);
        for (const auto& body_stmt : statement.for_body) {
          Statement cloned;
          if (!CloneStatement(body_stmt, rename, round, source_module,
                              flat_module, &cloned, diagnostics)) {
            return false;
          }
          out->block.push_back(std::move(cloned));
        }
      }
      return true;
    }
    // Too many rounds, or nobody can count them: a loop that runs.
    auto assign = [&](const std::string& lhs, const Expr& rhs,
                      std::vector<Statement>* where) {
      Statement stmt;
      stmt.kind = StatementKind::kAssign;
      stmt.assign.lhs = lhs;
      stmt.assign.rhs = gpga::CloneExpr(rhs);
      stmt.assign.nonblocking = false;
      Statement cloned;
      if (!CloneStatement(stmt, rename, params, source_module, flat_module,
                          &cloned, diagnostics)) {
        return false;
      }
      where->push_back(std::move(cloned));
      return true;
    };
    if (!assign(statement.for_init_lhs, *statement.for_init_rhs, &out->block)) {
      return false;
    }
    Statement loop;
    loop.kind = StatementKind::kWhile;
    loop.while_condition =
        CloneExprWithParams(*statement.for_condition, rename, params,
                            &source_module, diagnostics, nullptr);
    if (!loop.while_condition) {
      return false;
    }
    for (const auto& body_stmt : statement.for_body) {
      Statement cloned;
      if (!CloneStatement(body_stmt, rename, params, source_module, flat_module,
                          &cloned, diagnostics)) {
        return false;
      }
      loop.while_body.push_back(std::move(cloned));
    }
    if (!assign(statement.for_step_lhs, *statement.for_step_rhs,
                &loop.while_body)) {
      return false;
    }
    out->block.push_back(std::move(loop));
    return true;
  }
  if (statement.kind == StatementKind::kWhile) {
    if (!statement.while_condition) {
      diagnostics->Add(Severity::kError, "malformed while-loop");
      return false;
    }
    out->while_condition =
        CloneExprWithParams(*statement.while_condition, rename, params,
                            &source_module, diagnostics, nullptr);
    if (!out->while_condition) {
      return false;
    }
    for (const auto& body_stmt : statement.while_body) {
      Statement cloned;
      if (!CloneStatement(body_stmt, rename, params, source_module, flat_module,
                          &cloned, diagnostics)) {
        return false;
      }
      out->while_body.push_back(std::move(cloned));
    }
    return true;
  }
  if (statement.kind == StatementKind::kRepeat) {
    if (!statement.repeat_count) {
      diagnostics->Add(Severity::kError, "malformed repeat in v0");
      return false;
    }
    auto clone_repeat = [&]() -> bool {
      out->kind = StatementKind::kRepeat;
      out->repeat_count =
          CloneExprWithParams(*statement.repeat_count, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->repeat_count) {
        return false;
      }
      out->repeat_count = SimplifyExpr(std::move(out->repeat_count),
                                       flat_module);
      for (const auto& body_stmt : statement.repeat_body) {
        Statement cloned;
        if (!CloneStatement(body_stmt, rename, params, source_module,
                            flat_module, &cloned, diagnostics)) {
          return false;
        }
        out->repeat_body.push_back(std::move(cloned));
      }
      return true;
    };
    int64_t count = 0;
    if (TryEvalConstExprWithParams(*statement.repeat_count, params, &count)) {
      out->kind = StatementKind::kBlock;
      if (count < 0) {
        return true;
      }
      const int64_t kMaxIterations = 100000;
      if (count > kMaxIterations) {
        return clone_repeat();
      }
      for (int64_t i = 0; i < count; ++i) {
        for (const auto& body_stmt : statement.repeat_body) {
          Statement cloned;
          if (!CloneStatement(body_stmt, rename, params, source_module,
                              flat_module, &cloned, diagnostics)) {
            return false;
          }
          out->block.push_back(std::move(cloned));
        }
      }
      return true;
    }
    return clone_repeat();
  }
  if (statement.kind == StatementKind::kDelay) {
    out->kind = StatementKind::kDelay;
    if (statement.delay) {
      out->delay =
          CloneExprWithParams(*statement.delay, rename, params, &source_module,
                              diagnostics, nullptr);
      if (!out->delay) {
        return false;
      }
      out->delay =
          DelayInTicks(SimplifyExpr(std::move(out->delay), flat_module),
                       source_module, flat_module);
    }
    for (const auto& body_stmt : statement.delay_body) {
      Statement cloned;
      if (!CloneStatement(body_stmt, rename, params, source_module,
                          flat_module, &cloned, diagnostics)) {
        return false;
      }
      out->delay_body.push_back(std::move(cloned));
    }
    return true;
  }
  if (statement.kind == StatementKind::kEventControl) {
    out->kind = StatementKind::kEventControl;
    out->event_edge = statement.event_edge;
    for (const auto& item : statement.event_items) {
      EventItem cloned_item;
      cloned_item.edge = item.edge;
      if (item.expr) {
        cloned_item.expr =
            CloneExprWithParams(*item.expr, rename, params, &source_module,
                                diagnostics, nullptr);
        if (!cloned_item.expr) {
          return false;
        }
        cloned_item.expr =
            SimplifyExpr(std::move(cloned_item.expr), flat_module);
      }
      out->event_items.push_back(std::move(cloned_item));
    }
    if (statement.event_expr) {
      out->event_expr =
          CloneExprWithParams(*statement.event_expr, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->event_expr) {
        return false;
      }
      out->event_expr =
          SimplifyExpr(std::move(out->event_expr), flat_module);
    }
    for (const auto& body_stmt : statement.event_body) {
      Statement cloned;
      if (!CloneStatement(body_stmt, rename, params, source_module,
                          flat_module, &cloned, diagnostics)) {
        return false;
      }
      out->event_body.push_back(std::move(cloned));
    }
    return true;
  }
  if (statement.kind == StatementKind::kEventTrigger) {
    out->kind = StatementKind::kEventTrigger;
    out->trigger_target = rename(statement.trigger_target);
    return true;
  }
  if (statement.kind == StatementKind::kWait) {
    out->kind = StatementKind::kWait;
    if (statement.wait_condition) {
      out->wait_condition =
          CloneExprWithParams(*statement.wait_condition, rename, params,
                              &source_module, diagnostics, nullptr);
      if (!out->wait_condition) {
        return false;
      }
      out->wait_condition =
          SimplifyExpr(std::move(out->wait_condition), flat_module);
    }
    for (const auto& body_stmt : statement.wait_body) {
      Statement cloned;
      if (!CloneStatement(body_stmt, rename, params, source_module,
                          flat_module, &cloned, diagnostics)) {
        return false;
      }
      out->wait_body.push_back(std::move(cloned));
    }
    return true;
  }
  if (statement.kind == StatementKind::kForever) {
    out->kind = StatementKind::kForever;
    for (const auto& body_stmt : statement.forever_body) {
      Statement cloned;
      if (!CloneStatement(body_stmt, rename, params, source_module,
                          flat_module, &cloned, diagnostics)) {
        return false;
      }
      out->forever_body.push_back(std::move(cloned));
    }
    return true;
  }
  if (statement.kind == StatementKind::kFork) {
    out->kind = StatementKind::kFork;
    for (const auto& body_stmt : statement.fork_branches) {
      Statement cloned;
      if (!CloneStatement(body_stmt, rename, params, source_module,
                          flat_module, &cloned, diagnostics)) {
        return false;
      }
      out->fork_branches.push_back(std::move(cloned));
    }
    return true;
  }
  if (statement.kind == StatementKind::kDisable) {
    out->kind = StatementKind::kDisable;
    out->disable_target = rename(statement.disable_target);
    return true;
  }
  if (statement.kind == StatementKind::kTaskCall) {
    out->kind = StatementKind::kTaskCall;
    out->task_name = statement.task_name;
    if (g_task_renames) {
      auto it = g_task_renames->find(statement.task_name);
      if (it != g_task_renames->end()) {
        out->task_name = it->second;
      }
    }
    for (const auto& arg : statement.task_args) {
      auto cloned_arg =
          CloneExprWithParams(*arg, rename, params, &source_module,
                              diagnostics, nullptr);
      if (!cloned_arg) {
        return false;
      }
      out->task_args.push_back(std::move(cloned_arg));
    }
    if (!out->task_name.empty() && out->task_name.front() == '$') {
      for (auto& arg : out->task_args) {
        size_t at = 0;
        while (arg && arg->kind == ExprKind::kString &&
               (at = arg->string_value.find('%', at)) != std::string::npos) {
          const char spec =
              at + 1 < arg->string_value.size() ? arg->string_value[at + 1] : 0;
          if (spec == 'm' || spec == 'M') {
            arg->string_value.replace(at, 2, g_scope_path);
            at += g_scope_path.size();
          } else {
            at += 2;
          }
        }
      }
      TimesToTicks(&out->task_args, source_module, flat_module);
    }
    return true;
  }
  return true;
}

bool AddFlatNet(const std::string& name, int width, bool is_signed,
                NetType type, ChargeStrength charge,
                const std::vector<int>& array_dims, bool is_real,
                const std::string& hier_path, Module* out,
                std::unordered_set<std::string>* net_names,
                std::unordered_map<std::string, std::string>* flat_to_hier,
                Diagnostics* diagnostics) {
  if (net_names->count(name) > 0) {
    auto it = flat_to_hier->find(name);
    if (it != flat_to_hier->end() && it->second != hier_path) {
      diagnostics->Add(Severity::kError,
                       "flattened net name collision for '" + name + "'");
      return false;
    }
    return true;
  }
  Net net;
  net.type = type;
  net.name = name;
  net.width = width;
  net.is_signed = is_signed;
  net.is_real = is_real;
  net.charge = charge;
  int total = 0;
  if (!array_dims.empty()) {
    int64_t product = 1;
    for (int dim : array_dims) {
      if (dim <= 0 || product > (0x7FFFFFFF / dim)) {
        diagnostics->Add(Severity::kError,
                         "array size overflow in '" + name + "'");
        return false;
      }
      product *= dim;
    }
    total = static_cast<int>(product);
    for (int dim : array_dims) {
      net.array_dims.push_back(ArrayDim{dim, nullptr, nullptr});
    }
  }
  net.array_size = total;
  out->nets.push_back(std::move(net));
  net_names->insert(name);
  (*flat_to_hier)[name] = hier_path;
  return true;
}

uint64_t MaskForWidth64(int width) {
  if (width >= 64) {
    return 0xFFFFFFFFFFFFFFFFull;
  }
  if (width <= 0) {
    return 0ull;
  }
  return (1ull << width) - 1ull;
}

std::unique_ptr<Expr> MakeNumberExpr(uint64_t value) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kNumber;
  expr->number = value;
  expr->value_bits = value;
  return expr;
}

std::unique_ptr<Expr> MakeNumberExprWidth(uint64_t value, int width) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kNumber;
  expr->number = value;
  expr->value_bits = value;
  expr->has_width = true;
  expr->number_width = width;
  if (width >= 0 && width < 64) {
    uint64_t mask = MaskForWidth64(width);
    expr->number &= mask;
    expr->value_bits &= mask;
  }
  return expr;
}

std::unique_ptr<Expr> MakeNumberExprSignedWidth(int64_t value, int width) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kNumber;
  expr->is_signed = true;
  expr->has_width = true;
  expr->number_width = width;
  uint64_t bits = static_cast<uint64_t>(value);
  if (width < 64) {
    uint64_t mask = (width <= 0) ? 0ull : ((1ull << width) - 1ull);
    bits &= mask;
  }
  expr->number = bits;
  expr->value_bits = bits;
  return expr;
}

double BitsToDouble(uint64_t bits) {
  double value = 0.0;
  static_assert(sizeof(bits) == sizeof(value), "double size mismatch");
  std::memcpy(&value, &bits, sizeof(bits));
  return value;
}

uint64_t DoubleToBits(double value) {
  uint64_t bits = 0;
  static_assert(sizeof(bits) == sizeof(value), "double size mismatch");
  std::memcpy(&bits, &value, sizeof(bits));
  return bits;
}

std::unique_ptr<Expr> MakeRealLiteralExpr(double value) {
  uint64_t bits = DoubleToBits(value);
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kNumber;
  expr->number = bits;
  expr->value_bits = bits;
  expr->has_width = true;
  expr->number_width = 64;
  expr->is_real_literal = true;
  return expr;
}

std::unique_ptr<Expr> MakeIdentifierExpr(const std::string& name) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kIdentifier;
  expr->ident = name;
  return expr;
}

std::unique_ptr<Expr> MakeRangeSelectExpr(std::unique_ptr<Expr> base, int msb,
                                          int lsb) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kSelect;
  expr->base = std::move(base);
  expr->has_range = true;
  expr->msb = msb;
  expr->lsb = lsb;
  expr->msb_expr = MakeNumberExpr(static_cast<uint64_t>(msb));
  expr->lsb_expr = MakeNumberExpr(static_cast<uint64_t>(lsb));
  return expr;
}

std::unique_ptr<Expr> MakeUnaryExpr(char op, std::unique_ptr<Expr> operand) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kUnary;
  expr->unary_op = op;
  expr->operand = std::move(operand);
  return expr;
}

std::unique_ptr<Expr> MakeBinaryExpr(char op, std::unique_ptr<Expr> lhs,
                                     std::unique_ptr<Expr> rhs) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kBinary;
  expr->op = op;
  expr->lhs = std::move(lhs);
  expr->rhs = std::move(rhs);
  return expr;
}

std::unique_ptr<Expr> MakeTernaryExpr(std::unique_ptr<Expr> condition,
                                      std::unique_ptr<Expr> then_expr,
                                      std::unique_ptr<Expr> else_expr) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kTernary;
  expr->condition = std::move(condition);
  expr->then_expr = std::move(then_expr);
  expr->else_expr = std::move(else_expr);
  return expr;
}

std::unique_ptr<Expr> MakeAllXExpr(int width) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kNumber;
  expr->number = 0;
  expr->value_bits = 0;
  expr->x_bits = MaskForWidth64(width);
  expr->z_bits = 0;
  expr->has_width = true;
  expr->number_width = width;
  return expr;
}

std::unique_ptr<Expr> MakeAllZExpr(int width) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kNumber;
  expr->number = 0;
  expr->value_bits = 0;
  expr->x_bits = 0;
  expr->z_bits = MaskForWidth64(width);
  expr->has_width = true;
  expr->number_width = width;
  return expr;
}

bool IsArrayNet(const Module& module, const std::string& name,
                int* element_width) {
  for (const auto& net : module.nets) {
    if (net.name == name &&
        (net.array_size > 0 || !net.array_dims.empty())) {
      if (element_width) {
        *element_width = net.width;
      }
      return true;
    }
  }
  return false;
}

int SignalWidth(const Module& module, const std::string& name) {
  for (const auto& port : module.ports) {
    if (port.name == name) {
      return port.width;
    }
  }
  for (const auto& net : module.nets) {
    if (net.name == name) {
      return net.width;
    }
  }
  return 32;
}

bool SignalIsReal(const Module& module, const std::string& name) {
  for (const auto& port : module.ports) {
    if (port.name == name) {
      return port.is_real;
    }
  }
  for (const auto& net : module.nets) {
    if (net.name == name) {
      return net.is_real;
    }
  }
  return false;
}

int MinimalWidth(uint64_t value) {
  if (value == 0) {
    return 1;
  }
  int width = 0;
  while (value > 0) {
    value >>= 1;
    ++width;
  }
  return width;
}

int ExprWidth(const Expr& expr, const Module& module) {
  switch (expr.kind) {
    case ExprKind::kIdentifier:
      return SignalWidth(module, expr.ident);
    case ExprKind::kNumber:
      if (expr.has_width && expr.number_width > 0) {
        return expr.number_width;
      }
      return std::max(32, MinimalWidth(expr.number));
    case ExprKind::kString:
      return std::max<int>(
          1, static_cast<int>(expr.string_value.size() * 8));
    case ExprKind::kUnary:
      if (expr.unary_op == '!' || expr.unary_op == '&' ||
          expr.unary_op == '|' || expr.unary_op == '^' ||
          expr.unary_op == 'B') {
        return 1;
      }
      if (expr.unary_op == 'C') {
        return 32;
      }
      if (expr.unary_op == 'K') {
        return expr.number_width;
      }
      return expr.operand ? ExprWidth(*expr.operand, module) : 32;
    case ExprKind::kBinary: {
      if (expr.op == 'E' || expr.op == 'N' || expr.op == 'C' ||
          expr.op == 'c' || expr.op == 'W' || expr.op == 'w' ||
          expr.op == '<' || expr.op == '>' || expr.op == 'L' ||
          expr.op == 'G' || expr.op == 'A' || expr.op == 'O') {
        return 1;
      }
      if (expr.op == 'l' || expr.op == 'r' || expr.op == 'R') {
        return expr.lhs ? ExprWidth(*expr.lhs, module) : 32;
      }
      if (expr.op == 'p') {
        return expr.lhs ? ExprWidth(*expr.lhs, module) : 32;
      }
      int lhs = expr.lhs ? ExprWidth(*expr.lhs, module) : 32;
      int rhs = expr.rhs ? ExprWidth(*expr.rhs, module) : 32;
      return std::max(lhs, rhs);
    }
    case ExprKind::kTernary: {
      int t = expr.then_expr ? ExprWidth(*expr.then_expr, module) : 32;
      int e = expr.else_expr ? ExprWidth(*expr.else_expr, module) : 32;
      return std::max(t, e);
    }
    case ExprKind::kSelect: {
      if (expr.indexed_range && expr.indexed_width > 0) {
        return expr.indexed_width;
      }
      int lo = std::min(expr.msb, expr.lsb);
      int hi = std::max(expr.msb, expr.lsb);
      return hi - lo + 1;
    }
    case ExprKind::kIndex: {
      if (expr.base && expr.base->kind == ExprKind::kIdentifier) {
        int element_width = 0;
        if (IsArrayNet(module, expr.base->ident, &element_width)) {
          return element_width;
        }
      }
      return 1;
    }
    case ExprKind::kCall: {
      if (expr.ident == "$time") {
        return 64;
      }
      if (expr.ident == "$realtobits") {
        return 64;
      }
      const Function* func = FindFunction(module, expr.ident);
      return func ? func->width : 32;
    }
    case ExprKind::kConcat: {
      int total = 0;
      for (const auto& element : expr.elements) {
        total += ExprWidth(*element, module);
      }
      int repeats = std::max(0, expr.repeat);
      return total * repeats;
    }
  }
  return 32;
}

bool IsAllOnesExpr(const Expr& expr, const Module& module, int* width_out) {
  switch (expr.kind) {
    case ExprKind::kNumber: {
      if (expr.x_bits != 0 || expr.z_bits != 0) {
        return false;
      }
      int width = expr.has_width && expr.number_width > 0
                      ? expr.number_width
                      : MinimalWidth(expr.number);
      if (width_out) {
        *width_out = width;
      }
      if (width <= 0 || width > 64) {
        return false;
      }
      uint64_t mask =
          (width == 64) ? 0xFFFFFFFFFFFFFFFFull : ((1ull << width) - 1ull);
      return expr.number == mask;
    }
    case ExprKind::kString:
      return false;
    case ExprKind::kConcat: {
      int base_width = 0;
      for (const auto& element : expr.elements) {
        int element_width = 0;
        if (!IsAllOnesExpr(*element, module, &element_width)) {
          return false;
        }
        base_width += element_width;
      }
      if (base_width <= 0) {
        return false;
      }
      int repeats = std::max(0, expr.repeat);
      if (repeats == 0) {
        return false;
      }
      int total = base_width * repeats;
      if (width_out) {
        *width_out = total;
      }
      return true;
    }
    default:
      return false;
  }
}

std::unique_ptr<Expr> SimplifyExpr(std::unique_ptr<Expr> expr,
                                   const Module& module) {
  if (!expr) {
    return nullptr;
  }
  if (expr->kind == ExprKind::kUnary) {
    expr->operand = SimplifyExpr(std::move(expr->operand), module);
    if (expr->unary_op == '+' && expr->operand) {
      return std::move(expr->operand);
    }
    return expr;
  }
  if (expr->kind == ExprKind::kBinary) {
    expr->lhs = SimplifyExpr(std::move(expr->lhs), module);
    expr->rhs = SimplifyExpr(std::move(expr->rhs), module);
    if (!expr->lhs || !expr->rhs) {
      return expr;
    }
    if (expr->op == '&') {
      int lhs_width = ExprWidth(*expr->lhs, module);
      int rhs_width = ExprWidth(*expr->rhs, module);
      int expr_width = std::max(lhs_width, rhs_width);
      int mask_width = 0;
      if (IsAllOnesExpr(*expr->lhs, module, &mask_width) &&
          mask_width == expr_width && rhs_width == expr_width) {
        return std::move(expr->rhs);
      }
      if (IsAllOnesExpr(*expr->rhs, module, &mask_width) &&
          mask_width == expr_width && lhs_width == expr_width) {
        return std::move(expr->lhs);
      }
    }
    return expr;
  }
  if (expr->kind == ExprKind::kTernary) {
    expr->condition = SimplifyExpr(std::move(expr->condition), module);
    expr->then_expr = SimplifyExpr(std::move(expr->then_expr), module);
    expr->else_expr = SimplifyExpr(std::move(expr->else_expr), module);
    return expr;
  }
  if (expr->kind == ExprKind::kSelect) {
    expr->base = SimplifyExpr(std::move(expr->base), module);
    if (!expr->base) {
      return expr;
    }
    if (expr->has_range && !expr->indexed_range) {
      int base_width = ExprWidth(*expr->base, module);
      int lo = std::min(expr->msb, expr->lsb);
      int hi = std::max(expr->msb, expr->lsb);
      // A part of a signed number is unsigned, even if it is all of it.
      const bool same_sign = expr->base->kind != ExprKind::kIdentifier ||
                             !SignalSigned(module, expr->base->ident);
      if (lo == 0 && hi == base_width - 1 && same_sign) {
        return std::move(expr->base);
      }
    }
    return expr;
  }
  if (expr->kind == ExprKind::kIndex) {
    expr->base = SimplifyExpr(std::move(expr->base), module);
    expr->index = SimplifyExpr(std::move(expr->index), module);
    return expr;
  }
  if (expr->kind == ExprKind::kConcat) {
    for (auto& element : expr->elements) {
      element = SimplifyExpr(std::move(element), module);
    }
    // Braces around a single value shut the context out: "{a + b}" keeps its
    // own width, and "{x}" is unsigned. They go only where that is so anyway.
    if (expr->repeat == 1 && expr->elements.size() == 1 &&
        expr->elements[0] &&
        (expr->elements[0]->kind == ExprKind::kConcat ||
         expr->elements[0]->kind == ExprKind::kSelect)) {
      return std::move(expr->elements[0]);
    }
    return expr;
  }
  return expr;
}

/// A constant that does not fit into 64 bits: a text or a wide number.
bool IsLongConstant(const Expr& expr, const ParamBindings& params) {
  std::unordered_set<std::string> names;
  CollectIdentifiers(expr, &names);
  for (const auto& name : names) {
    if (params.values.count(name) == 0 && params.exprs.count(name) == 0) {
      return false;
    }
  }
  std::function<bool(const Expr*)> calls = [&](const Expr* part) {
    if (!part) {
      return false;
    }
    if (part->kind == ExprKind::kCall) {
      return true;
    }
    for (const auto* inner :
         {&part->operand, &part->lhs, &part->rhs, &part->condition,
          &part->then_expr, &part->else_expr, &part->base, &part->index,
          &part->msb_expr, &part->lsb_expr, &part->repeat_expr}) {
      if (calls(inner->get())) {
        return true;
      }
    }
    for (const auto& element : part->elements) {
      if (calls(element.get())) {
        return true;
      }
    }
    return false;
  };
  return !calls(&expr);
}

/// Operators on numbers like 8'sb1010 only (a shift may be by a plain 3).
bool AllSized(const Expr& expr) {
  if (expr.kind == ExprKind::kNumber) {
    return expr.has_width && expr.has_base && !expr.is_unsized &&
           !expr.is_real_literal && (expr.x_bits | expr.z_bits) == 0u;
  }
  if (expr.kind == ExprKind::kUnary) {
    return std::strchr("+-~", expr.unary_op) != nullptr && expr.operand &&
           AllSized(*expr.operand);
  }
  if (expr.kind != ExprKind::kBinary || !expr.lhs || !expr.rhs ||
      !AllSized(*expr.lhs)) {
    return false;
  }
  if (std::strchr("lrR", expr.op) != nullptr) {
    return AllSized(*expr.rhs) || expr.rhs->kind == ExprKind::kNumber;
  }
  return std::strchr("+-*/%&|^", expr.op) != nullptr && AllSized(*expr.rhs);
}

bool HasSign(const Expr& expr) {
  if (expr.kind == ExprKind::kUnary) {
    return HasSign(*expr.operand);
  }
  if (expr.kind == ExprKind::kBinary) {
    return HasSign(*expr.lhs) &&
           (std::strchr("lrR", expr.op) != nullptr || HasSign(*expr.rhs));
  }
  return expr.is_signed;
}

bool BuildParamBindings(const Module& module, const Instance* instance,
                        const ParamBindings* outer_params, ParamBindings* out,
                        Diagnostics* diagnostics) {
  ParamBindings bindings;
  std::unordered_map<std::string, bool> param_is_local;
  std::vector<const Parameter*> overridable;
  for (const auto& param : module.parameters) {
    param_is_local[param.name] = param.is_local;
    if (!param.is_local) {
      overridable.push_back(&param);
    }
  }

  std::vector<const ParamOverride*> positional_overrides;
  std::unordered_map<std::string, const ParamOverride*> named_overrides;
  bool has_positional = false;
  bool has_named = false;
  if (instance) {
    for (const auto& override_item : instance->param_overrides) {
      if (!override_item.expr) {
        continue;
      }
      if (override_item.name.empty()) {
        has_positional = true;
        positional_overrides.push_back(&override_item);
      } else {
        has_named = true;
        if (named_overrides.count(override_item.name) > 0) {
          diagnostics->Add(Severity::kError,
                           "duplicate parameter override '" +
                               override_item.name + "' in instance '" +
                               instance->name + "'");
          return false;
        }
        auto it = param_is_local.find(override_item.name);
        if (it == param_is_local.end()) {
          diagnostics->Add(Severity::kError,
                           "unknown parameter '" + override_item.name +
                               "' in instance '" + instance->name + "'");
          return false;
        }
        if (it->second) {
          diagnostics->Add(Severity::kError,
                           "cannot override localparam '" +
                               override_item.name + "' in instance '" +
                               instance->name + "'");
          return false;
        }
        named_overrides[override_item.name] = &override_item;
      }
    }
  }

  if (has_positional && has_named) {
    diagnostics->Add(Severity::kError,
                     "cannot mix named and positional parameter overrides");
    return false;
  }
  if (has_positional &&
      positional_overrides.size() > overridable.size()) {
    diagnostics->Add(Severity::kError,
                     "too many positional parameter overrides");
    return false;
  }

  size_t positional_index = 0;
  for (const auto& param : module.parameters) {
    const Expr* expr = param.value.get();
    const ParamBindings* eval_params = &bindings;
    if (!param.is_local) {
      if (has_positional && positional_index < positional_overrides.size()) {
        expr = positional_overrides[positional_index++]->expr.get();
        eval_params = outer_params ? outer_params : &bindings;
      } else if (has_named) {
        auto it = named_overrides.find(param.name);
        if (it != named_overrides.end()) {
          expr = it->second->expr.get();
          eval_params = outer_params ? outer_params : &bindings;
        }
      }
    }
    if (!expr) {
      diagnostics->Add(Severity::kError,
                       "missing value for parameter '" + param.name + "'");
      return false;
    }
    double real_value = 0.0;
    bool is_real = param.is_real;
    std::unique_ptr<Expr> rounded;
    if (!is_real && CallsRealFunction(*expr, module)) {
      // "parameter P = f(1);" takes the type of its value, "integer P" rounds.
      if (param.width == 0 && !param.has_sign && !param.msb_expr) {
        is_real = true;
      } else {
        if (!EvalConstExprRealValueWithFunctions(
                *expr, *eval_params, module, &real_value, diagnostics,
                "parameter '" + param.name + "'")) {
          return false;
        }
        rounded = MakeNumberExprSignedWidth(std::llround(real_value), 64);
        expr = rounded.get();
      }
    }
    if (is_real) {
      if (eval_params == &bindings) {
        if (!EvalConstExprRealValueWithFunctions(
                *expr, bindings, module, &real_value, diagnostics,
                "parameter '" + param.name + "'")) {
          return false;
        }
      } else {
        if (!EvalConstExprRealValueWithFunctions(
                *expr, *eval_params, module, &real_value, diagnostics,
                "parameter '" + param.name + "'")) {
          return false;
        }
      }
      bindings.real_values[param.name] = DoubleToBits(real_value);
    } else {
      int64_t value = 0;
      Diagnostics scratch;
      if (EvalConstExprValueWithFunctions(*expr, *eval_params, module, &value,
                                          &scratch,
                                          "parameter '" + param.name + "'")) {
        bindings.values[param.name] = value;
      } else if (!IsLongConstant(*expr, *eval_params)) {
        EvalConstExprValueWithFunctions(*expr, *eval_params, module, &value,
                                        diagnostics,
                                        "parameter '" + param.name + "'");
        return false;
      }
    }
    const ParamBindings* expr_params =
        eval_params == &bindings ? &bindings : eval_params;
    auto resolved = CloneExprWithParams(
        *expr, [](const std::string& ident) { return ident; }, *expr_params,
        &module, diagnostics, nullptr);
    if (!resolved) {
      return false;
    }
    ConstScope empty_scope;
    std::unordered_set<std::string> call_stack;
    if (is_real) {
      resolved = MakeRealLiteralExpr(real_value);
    } else {
      if (!ResolveConstFunctionCalls(resolved.get(), module, *expr_params,
                                     empty_scope, diagnostics, &call_stack)) {
        return false;
      }
      int width = param.width;
      if (param.msb_expr && param.lsb_expr &&
          !ResolveRangeWidth(param.width, param.msb_expr, param.lsb_expr,
                             bindings, module, &width, diagnostics,
                             "parameter '" + param.name + "'")) {
        return false;
      }
      bool is_signed = param.is_signed;
      const Expr* digits = resolved.get();
      while (digits->kind == ExprKind::kUnary && digits->operand &&
             (digits->unary_op == '-' || digits->unary_op == '+')) {
        digits = digits->operand.get();
      }
      if (width == 0 && !param.has_sign && digits != resolved.get() &&
          digits->kind == ExprKind::kNumber && !digits->is_real_literal) {
        // "-1" is one number from here on, not an operator and a number.
        width = digits->has_width ? digits->number_width : 32;
        is_signed = digits->is_signed || !digits->has_base;
      }
      if (width == 0 && !param.has_sign && AllSized(*resolved)) {
        // The parameter stands for its value, not for the operators: what is
        // around it later must not reach into them.
        width = ExprWidth(*resolved, module);
        is_signed = HasSign(*resolved);
      }
      if (width == 0 && param.has_sign) {
        width = resolved->kind == ExprKind::kNumber && resolved->has_width
                    ? resolved->number_width
                    : 32;
      }
      if (width > 0) {
        resolved = MakeCastExpr(std::move(resolved), width, is_signed);
        auto it = bindings.values.find(param.name);
        if (it != bindings.values.end() && width < 64) {
          uint64_t bits =
              static_cast<uint64_t>(it->second) & MaskForWidth64(width);
          if (is_signed && ((bits >> (width - 1)) & 1u) != 0u) {
            bits |= ~MaskForWidth64(width);
          }
          it->second = static_cast<int64_t>(bits);
        }
        FourStateValue exact;
        if (width <= 64 &&
            gpga::EvalConstExpr4State(*resolved, {}, &exact, nullptr) &&
            !exact.HasXorZ()) {
          auto number = MakeNumberExpr(exact.value_bits & MaskForWidth64(width));
          number->value_bits = number->number;
          number->number_width = width;
          number->has_width = true;
          number->is_signed = is_signed;
          resolved = std::move(number);
        }
      }
    }
    bindings.exprs[param.name] = std::move(resolved);
  }

  if (has_positional &&
      positional_index < positional_overrides.size()) {
    diagnostics->Add(Severity::kError,
                     "too many positional parameter overrides");
    return false;
  }

  *out = std::move(bindings);
  return true;
}

void CollectAssignedSignals(const Statement& statement,
                            std::unordered_set<std::string>* out) {
  switch (statement.kind) {
    case StatementKind::kAssign:
      out->insert(statement.assign.lhs);
      break;
    case StatementKind::kIf:
      for (const auto& stmt : statement.then_branch) {
        CollectAssignedSignals(stmt, out);
      }
      for (const auto& stmt : statement.else_branch) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kBlock:
      for (const auto& stmt : statement.block) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kCase:
      for (const auto& item : statement.case_items) {
        for (const auto& stmt : item.body) {
          CollectAssignedSignals(stmt, out);
        }
      }
      for (const auto& stmt : statement.default_branch) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kFor:
      for (const auto& stmt : statement.for_body) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kWhile:
      for (const auto& stmt : statement.while_body) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kRepeat:
      for (const auto& stmt : statement.repeat_body) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kDelay:
      for (const auto& stmt : statement.delay_body) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kEventControl:
      for (const auto& stmt : statement.event_body) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kWait:
      for (const auto& stmt : statement.wait_body) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kForever:
      for (const auto& stmt : statement.forever_body) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kFork:
      for (const auto& stmt : statement.fork_branches) {
        CollectAssignedSignals(stmt, out);
      }
      break;
    case StatementKind::kDisable:
    case StatementKind::kTaskCall:
    case StatementKind::kEventTrigger:
    case StatementKind::kForce:
    case StatementKind::kRelease:
      break;
  }
}

bool ExprHasUnsupportedCall(const Expr& expr, std::string* name_out) {
  if (expr.kind == ExprKind::kCall) {
    if (expr.ident != "$time" && expr.ident != "$stime" &&
        expr.ident != "$realtime" &&
        expr.ident != "$realtobits" && expr.ident != "$bitstoreal" &&
        expr.ident != "$rtoi" && expr.ident != "$itor" &&
        expr.ident != "$log10" && expr.ident != "$ln" &&
        expr.ident != "$exp" && expr.ident != "$sqrt" &&
        expr.ident != "$pow" && expr.ident != "$floor" &&
        expr.ident != "$ceil" && expr.ident != "$sin" &&
        expr.ident != "$cos" && expr.ident != "$tan" &&
        expr.ident != "$asin" && expr.ident != "$acos" &&
        expr.ident != "$atan" && expr.ident != "$atan2" &&
        expr.ident != "$hypot" && expr.ident != "$sinh" &&
        expr.ident != "$cosh" && expr.ident != "$tanh" &&
        expr.ident != "$asinh" && expr.ident != "$acosh" &&
        expr.ident != "$atanh" &&
        expr.ident != "$fopen" && expr.ident != "$fclose" &&
        expr.ident != "$fgetc" && expr.ident != "$fgets" &&
        expr.ident != "$feof" && expr.ident != "$ftell" &&
        expr.ident != "$fseek" && expr.ident != "$ferror" &&
        expr.ident != "$rewind" &&
        expr.ident != "$ungetc" && expr.ident != "$fread" &&
        expr.ident != "$fscanf" && expr.ident != "$sscanf" &&
        expr.ident != "$test$plusargs" && expr.ident != "$value$plusargs") {
      if (name_out) {
        *name_out = expr.ident;
      }
      return true;
    }
    return false;
  }
  switch (expr.kind) {
    case ExprKind::kUnary:
      return expr.operand && ExprHasUnsupportedCall(*expr.operand, name_out);
    case ExprKind::kBinary:
      return (expr.lhs && ExprHasUnsupportedCall(*expr.lhs, name_out)) ||
             (expr.rhs && ExprHasUnsupportedCall(*expr.rhs, name_out));
    case ExprKind::kTernary:
      return (expr.condition &&
              ExprHasUnsupportedCall(*expr.condition, name_out)) ||
             (expr.then_expr &&
              ExprHasUnsupportedCall(*expr.then_expr, name_out)) ||
             (expr.else_expr &&
              ExprHasUnsupportedCall(*expr.else_expr, name_out));
    case ExprKind::kSelect:
      return (expr.base && ExprHasUnsupportedCall(*expr.base, name_out)) ||
             (expr.msb_expr &&
              ExprHasUnsupportedCall(*expr.msb_expr, name_out)) ||
             (expr.lsb_expr &&
              ExprHasUnsupportedCall(*expr.lsb_expr, name_out));
    case ExprKind::kIndex:
      return (expr.base && ExprHasUnsupportedCall(*expr.base, name_out)) ||
             (expr.index && ExprHasUnsupportedCall(*expr.index, name_out));
    case ExprKind::kConcat:
      if (expr.repeat_expr &&
          ExprHasUnsupportedCall(*expr.repeat_expr, name_out)) {
        return true;
      }
      for (const auto& element : expr.elements) {
        if (element && ExprHasUnsupportedCall(*element, name_out)) {
          return true;
        }
      }
      return false;
    case ExprKind::kIdentifier:
    case ExprKind::kNumber:
    case ExprKind::kString:
      return false;
    case ExprKind::kCall:
      return false;
  }
  return false;
}

bool IsIoSystemFunctionName(const std::string& name) {
  return name == "$fopen" || name == "$fclose" || name == "$fgetc" ||
         name == "$fgets" || name == "$feof" || name == "$fscanf" ||
         name == "$sscanf" || name == "$ftell" || name == "$fseek" ||
         name == "$ferror" || name == "$ungetc" || name == "$fread" ||
         name == "$rewind" || name == "$test$plusargs" ||
         name == "$value$plusargs";
}

bool ExprFindIoCall(const Expr& expr, std::string* name_out) {
  if (expr.kind == ExprKind::kCall) {
    if (IsIoSystemFunctionName(expr.ident)) {
      if (name_out) {
        *name_out = expr.ident;
      }
      return true;
    }
    for (const auto& arg : expr.call_args) {
      if (arg && ExprFindIoCall(*arg, name_out)) {
        return true;
      }
    }
    return false;
  }
  switch (expr.kind) {
    case ExprKind::kUnary:
      return expr.operand && ExprFindIoCall(*expr.operand, name_out);
    case ExprKind::kBinary:
      return (expr.lhs && ExprFindIoCall(*expr.lhs, name_out)) ||
             (expr.rhs && ExprFindIoCall(*expr.rhs, name_out));
    case ExprKind::kTernary:
      return (expr.condition &&
              ExprFindIoCall(*expr.condition, name_out)) ||
             (expr.then_expr && ExprFindIoCall(*expr.then_expr, name_out)) ||
             (expr.else_expr && ExprFindIoCall(*expr.else_expr, name_out));
    case ExprKind::kSelect:
      return (expr.base && ExprFindIoCall(*expr.base, name_out)) ||
             (expr.msb_expr && ExprFindIoCall(*expr.msb_expr, name_out)) ||
             (expr.lsb_expr && ExprFindIoCall(*expr.lsb_expr, name_out));
    case ExprKind::kIndex:
      return (expr.base && ExprFindIoCall(*expr.base, name_out)) ||
             (expr.index && ExprFindIoCall(*expr.index, name_out));
    case ExprKind::kConcat:
      if (expr.repeat_expr && ExprFindIoCall(*expr.repeat_expr, name_out)) {
        return true;
      }
      for (const auto& element : expr.elements) {
        if (element && ExprFindIoCall(*element, name_out)) {
          return true;
        }
      }
      return false;
    case ExprKind::kIdentifier:
    case ExprKind::kNumber:
    case ExprKind::kString:
      return false;
    case ExprKind::kCall:
      return false;
  }
  return false;
}

bool ExprIsSingleIoCall(const Expr& expr) {
  if (expr.kind != ExprKind::kCall || !IsIoSystemFunctionName(expr.ident)) {
    return false;
  }
  for (const auto& arg : expr.call_args) {
    if (arg && ExprFindIoCall(*arg, nullptr)) {
      return false;
    }
  }
  return true;
}

bool ExprIsNegatedIoCall(const Expr& expr, const std::string& name) {
  if (expr.kind != ExprKind::kUnary || expr.unary_op != '!' || !expr.operand) {
    return false;
  }
  if (expr.operand->kind != ExprKind::kCall ||
      expr.operand->ident != name) {
    return false;
  }
  return ExprIsSingleIoCall(*expr.operand);
}

bool ExprIsAllowedIoIfCondition(const Expr& expr) {
  if (ExprIsSingleIoCall(expr)) {
    return expr.ident == "$test$plusargs" || expr.ident == "$value$plusargs" ||
           expr.ident == "$feof";
  }
  return ExprIsNegatedIoCall(expr, "$test$plusargs") ||
         ExprIsNegatedIoCall(expr, "$value$plusargs") ||
         ExprIsNegatedIoCall(expr, "$feof");
}

// --- Plusargs hoisting --------------------------------------------------
// $test$plusargs/$value$plusargs are answered by the host. Codegen handles
// the standalone forms (`x = $test$plusargs(..)`, `if ([!]$test$plusargs(..))`)
// as host services; inside a larger expression the call would otherwise be a
// compile-time constant. Hoist each such call into a temporary assigned by its
// own standalone statement immediately before the statement that uses it.
bool ExprIsPlusargsCall(const Expr& expr) {
  return expr.kind == ExprKind::kCall &&
         (expr.ident == "$test$plusargs" || expr.ident == "$value$plusargs");
}

bool ExprContainsPlusargsCall(const Expr* expr) {
  if (!expr) {
    return false;
  }
  if (ExprIsPlusargsCall(*expr)) {
    return true;
  }
  if (ExprContainsPlusargsCall(expr->operand.get()) ||
      ExprContainsPlusargsCall(expr->lhs.get()) ||
      ExprContainsPlusargsCall(expr->rhs.get()) ||
      ExprContainsPlusargsCall(expr->condition.get()) ||
      ExprContainsPlusargsCall(expr->then_expr.get()) ||
      ExprContainsPlusargsCall(expr->else_expr.get()) ||
      ExprContainsPlusargsCall(expr->base.get()) ||
      ExprContainsPlusargsCall(expr->index.get()) ||
      ExprContainsPlusargsCall(expr->msb_expr.get()) ||
      ExprContainsPlusargsCall(expr->lsb_expr.get()) ||
      ExprContainsPlusargsCall(expr->repeat_expr.get())) {
    return true;
  }
  for (const auto& element : expr->elements) {
    if (ExprContainsPlusargsCall(element.get())) {
      return true;
    }
  }
  for (const auto& arg : expr->call_args) {
    if (ExprContainsPlusargsCall(arg.get())) {
      return true;
    }
  }
  return false;
}

struct PlusargsHoister {
  Module* module = nullptr;
  std::unordered_set<std::string> used_names;
  int counter = 0;

  std::string NewTemp() {
    std::string name;
    do {
      name = "__gpga_plusarg" + std::to_string(counter++);
    } while (used_names.count(name) > 0u);
    used_names.insert(name);
    Net net;
    net.type = NetType::kReg;
    net.name = name;
    net.width = 32;  // the functions return an integer
    net.is_signed = true;
    module->nets.push_back(std::move(net));
    return name;
  }

  // Replace every plusargs call under *slot with a temporary; the standalone
  // assignments computing them are appended to *pre in evaluation order.
  void HoistExpr(std::unique_ptr<Expr>* slot, std::vector<Statement>* pre) {
    if (!slot || !*slot) {
      return;
    }
    Expr& expr = **slot;
    if (ExprIsPlusargsCall(expr)) {
      const std::string temp = NewTemp();
      Statement assign;
      assign.kind = StatementKind::kAssign;
      assign.assign.lhs = temp;
      assign.assign.nonblocking = false;
      assign.assign.rhs = std::move(*slot);
      pre->push_back(std::move(assign));
      auto ident = std::make_unique<Expr>();
      ident->kind = ExprKind::kIdentifier;
      ident->ident = temp;
      *slot = std::move(ident);
      return;
    }
    HoistExpr(&expr.operand, pre);
    HoistExpr(&expr.lhs, pre);
    HoistExpr(&expr.rhs, pre);
    HoistExpr(&expr.condition, pre);
    HoistExpr(&expr.then_expr, pre);
    HoistExpr(&expr.else_expr, pre);
    HoistExpr(&expr.base, pre);
    HoistExpr(&expr.index, pre);
    HoistExpr(&expr.msb_expr, pre);
    HoistExpr(&expr.lsb_expr, pre);
    HoistExpr(&expr.repeat_expr, pre);
    for (auto& element : expr.elements) {
      HoistExpr(&element, pre);
    }
    for (auto& arg : expr.call_args) {
      HoistExpr(&arg, pre);
    }
  }

  // Statements that must run before `stmt` (in the same list).
  std::vector<Statement> HoistStatement(Statement* stmt) {
    std::vector<Statement> pre;
    if (stmt->kind == StatementKind::kAssign && !stmt->is_procedural &&
        stmt->assign.rhs && !ExprIsPlusargsCall(*stmt->assign.rhs) &&
        ExprContainsPlusargsCall(stmt->assign.rhs.get())) {
      HoistExpr(&stmt->assign.rhs, &pre);
    } else if (stmt->kind == StatementKind::kIf && stmt->condition &&
               ExprContainsPlusargsCall(stmt->condition.get()) &&
               !ExprIsAllowedIoIfCondition(*stmt->condition)) {
      HoistExpr(&stmt->condition, &pre);
    }
    return pre;
  }

  void HoistList(std::vector<Statement>* list) {
    for (size_t i = 0; i < list->size(); ++i) {
      HoistChildren(&(*list)[i]);
      std::vector<Statement> pre = HoistStatement(&(*list)[i]);
      if (pre.empty()) {
        continue;
      }
      const size_t count = pre.size();
      list->insert(list->begin() + static_cast<std::ptrdiff_t>(i),
                   std::make_move_iterator(pre.begin()),
                   std::make_move_iterator(pre.end()));
      i += count;
    }
  }

  void HoistChildren(Statement* stmt) {
    HoistList(&stmt->then_branch);
    HoistList(&stmt->else_branch);
    HoistList(&stmt->block);
    HoistList(&stmt->for_body);
    HoistList(&stmt->while_body);
    HoistList(&stmt->repeat_body);
    HoistList(&stmt->delay_body);
    HoistList(&stmt->event_body);
    HoistList(&stmt->wait_body);
    HoistList(&stmt->forever_body);
    HoistList(&stmt->default_branch);
    for (auto& item : stmt->case_items) {
      HoistList(&item.body);
    }
    // Each fork branch is one process: wrap instead of adding branches.
    for (auto& branch : stmt->fork_branches) {
      HoistChildren(&branch);
      std::vector<Statement> pre = HoistStatement(&branch);
      if (pre.empty()) {
        continue;
      }
      Statement wrapped;
      wrapped.kind = StatementKind::kBlock;
      wrapped.block = std::move(pre);
      wrapped.block.push_back(std::move(branch));
      branch = std::move(wrapped);
    }
  }
};

void HoistPlusargsCalls(Module* module) {
  PlusargsHoister hoister;
  hoister.module = module;
  for (const auto& net : module->nets) {
    hoister.used_names.insert(net.name);
  }
  for (auto& block : module->always_blocks) {
    hoister.HoistList(&block.statements);
  }
  for (auto& task : module->tasks) {
    hoister.HoistList(&task.body);
  }
}

bool ExprIsAllowedIoWhileCondition(const Expr& expr) {
  if (ExprIsSingleIoCall(expr)) {
    return expr.ident == "$feof";
  }
  return ExprIsNegatedIoCall(expr, "$feof");
}

bool ExprHasOnlyAllowedIoCalls(
    const Expr& expr,
    const std::unordered_set<std::string>& allowed) {
  if (expr.kind == ExprKind::kCall) {
    if (IsIoSystemFunctionName(expr.ident) &&
        allowed.count(expr.ident) == 0) {
      return false;
    }
    for (const auto& arg : expr.call_args) {
      if (arg && !ExprHasOnlyAllowedIoCalls(*arg, allowed)) {
        return false;
      }
    }
    return true;
  }
  switch (expr.kind) {
    case ExprKind::kUnary:
      return expr.operand ? ExprHasOnlyAllowedIoCalls(*expr.operand, allowed)
                          : true;
    case ExprKind::kBinary:
      return (expr.lhs ? ExprHasOnlyAllowedIoCalls(*expr.lhs, allowed) : true) &&
             (expr.rhs ? ExprHasOnlyAllowedIoCalls(*expr.rhs, allowed) : true);
    case ExprKind::kTernary:
      return (expr.condition
                  ? ExprHasOnlyAllowedIoCalls(*expr.condition, allowed)
                  : true) &&
             (expr.then_expr
                  ? ExprHasOnlyAllowedIoCalls(*expr.then_expr, allowed)
                  : true) &&
             (expr.else_expr
                  ? ExprHasOnlyAllowedIoCalls(*expr.else_expr, allowed)
                  : true);
    case ExprKind::kSelect:
      return (expr.base ? ExprHasOnlyAllowedIoCalls(*expr.base, allowed)
                        : true) &&
             (expr.msb_expr ? ExprHasOnlyAllowedIoCalls(*expr.msb_expr, allowed)
                            : true) &&
             (expr.lsb_expr ? ExprHasOnlyAllowedIoCalls(*expr.lsb_expr, allowed)
                            : true);
    case ExprKind::kIndex:
      return (expr.base ? ExprHasOnlyAllowedIoCalls(*expr.base, allowed)
                        : true) &&
             (expr.index ? ExprHasOnlyAllowedIoCalls(*expr.index, allowed)
                         : true);
    case ExprKind::kConcat:
      if (expr.repeat_expr &&
          !ExprHasOnlyAllowedIoCalls(*expr.repeat_expr, allowed)) {
        return false;
      }
      for (const auto& element : expr.elements) {
        if (element && !ExprHasOnlyAllowedIoCalls(*element, allowed)) {
          return false;
        }
      }
      return true;
    case ExprKind::kIdentifier:
    case ExprKind::kNumber:
    case ExprKind::kString:
      return true;
    case ExprKind::kCall:
      return true;
  }
  return true;
}

bool ValidateNoIoCallsInExpr(const Expr* expr, const std::string& context,
                             Diagnostics* diagnostics) {
  if (!expr) {
    return true;
  }
  std::string name;
  if (ExprFindIoCall(*expr, &name)) {
    diagnostics->Add(Severity::kError,
                     "file I/O system function '" + name +
                         "' not supported in " + context);
    return false;
  }
  return true;
}

bool ValidateIoSystemFunctionUse(const Statement& statement,
                                 Diagnostics* diagnostics) {
  switch (statement.kind) {
    case StatementKind::kAssign: {
      const auto& assign = statement.assign;
      if (!ValidateNoIoCallsInExpr(assign.lhs_index.get(),
                                   "assignment index expression", diagnostics)) {
        return false;
      }
      for (const auto& idx : assign.lhs_indices) {
        if (!ValidateNoIoCallsInExpr(idx.get(),
                                     "assignment index expression", diagnostics)) {
          return false;
        }
      }
      if (!ValidateNoIoCallsInExpr(assign.lhs_msb_expr.get(),
                                   "assignment range expression", diagnostics)) {
        return false;
      }
      if (!ValidateNoIoCallsInExpr(assign.lhs_lsb_expr.get(),
                                   "assignment range expression", diagnostics)) {
        return false;
      }
      if (assign.rhs) {
        std::string name;
        if (ExprFindIoCall(*assign.rhs, &name)) {
          if (!ExprIsSingleIoCall(*assign.rhs)) {
            static const std::unordered_set<std::string> kAllowedIoAssignments =
                {"$test$plusargs", "$value$plusargs"};
            if (!ExprHasOnlyAllowedIoCalls(*assign.rhs,
                                           kAllowedIoAssignments)) {
              diagnostics->Add(
                  Severity::kError,
                  "file I/O system function '" + name +
                      "' must be a standalone assignment expression");
              return false;
            }
          }
        }
      }
      if (!ValidateNoIoCallsInExpr(assign.delay.get(), "assignment delay",
                                   diagnostics)) {
        return false;
      }
      return true;
    }
    case StatementKind::kIf:
      if (statement.condition) {
        std::string name;
        if (ExprFindIoCall(*statement.condition, &name)) {
          if (!ExprIsAllowedIoIfCondition(*statement.condition)) {
            diagnostics->Add(
                Severity::kError,
                "file I/O system function '" + name +
                    "' only supported in if() when used as $test$plusargs, "
                    "$value$plusargs, or $feof");
            return false;
          }
        }
      }
      for (const auto& stmt : statement.then_branch) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      for (const auto& stmt : statement.else_branch) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kBlock:
      for (const auto& stmt : statement.block) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kCase:
      if (!ValidateNoIoCallsInExpr(statement.case_expr.get(),
                                   "case expression", diagnostics)) {
        return false;
      }
      for (const auto& item : statement.case_items) {
        for (const auto& label : item.labels) {
          if (!ValidateNoIoCallsInExpr(label.get(), "case label",
                                       diagnostics)) {
            return false;
          }
        }
        for (const auto& stmt : item.body) {
          if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
            return false;
          }
        }
      }
      for (const auto& stmt : statement.default_branch) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kFor:
      if (!ValidateNoIoCallsInExpr(statement.for_init_rhs.get(),
                                   "for init expression", diagnostics)) {
        return false;
      }
      if (!ValidateNoIoCallsInExpr(statement.for_condition.get(),
                                   "for condition expression", diagnostics)) {
        return false;
      }
      if (!ValidateNoIoCallsInExpr(statement.for_step_rhs.get(),
                                   "for step expression", diagnostics)) {
        return false;
      }
      for (const auto& stmt : statement.for_body) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kWhile:
      if (statement.while_condition) {
        std::string name;
        if (ExprFindIoCall(*statement.while_condition, &name)) {
          if (!ExprIsAllowedIoWhileCondition(*statement.while_condition)) {
            diagnostics->Add(
                Severity::kError,
                "file I/O system function '" + name +
                    "' only supported in while() when used as $feof");
            return false;
          }
        }
      }
      for (const auto& stmt : statement.while_body) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kRepeat:
      if (!ValidateNoIoCallsInExpr(statement.repeat_count.get(),
                                   "repeat count expression", diagnostics)) {
        return false;
      }
      for (const auto& stmt : statement.repeat_body) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kDelay:
      if (!ValidateNoIoCallsInExpr(statement.delay.get(), "delay expression",
                                   diagnostics)) {
        return false;
      }
      for (const auto& stmt : statement.delay_body) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kEventControl:
      if (!ValidateNoIoCallsInExpr(statement.event_expr.get(),
                                   "event control expression", diagnostics)) {
        return false;
      }
      for (const auto& stmt : statement.event_body) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kWait:
      if (!ValidateNoIoCallsInExpr(statement.wait_condition.get(),
                                   "wait expression", diagnostics)) {
        return false;
      }
      for (const auto& stmt : statement.wait_body) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kForever:
      for (const auto& stmt : statement.forever_body) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kFork:
      for (const auto& stmt : statement.fork_branches) {
        if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kTaskCall:
      for (const auto& arg : statement.task_args) {
        if (!ValidateNoIoCallsInExpr(arg.get(), "system task argument",
                                     diagnostics)) {
          return false;
        }
      }
      return true;
    case StatementKind::kEventTrigger:
    case StatementKind::kDisable:
    case StatementKind::kForce:
    case StatementKind::kRelease:
      return true;
  }
  return true;
}

bool ExprHasSystemCall(const Expr& expr) {
  if (expr.kind == ExprKind::kCall) {
    return !expr.ident.empty() && expr.ident.front() == '$' &&
           expr.ident != "$time";
  }
  switch (expr.kind) {
    case ExprKind::kUnary:
      return expr.operand && ExprHasSystemCall(*expr.operand);
    case ExprKind::kBinary:
      return (expr.lhs && ExprHasSystemCall(*expr.lhs)) ||
             (expr.rhs && ExprHasSystemCall(*expr.rhs));
    case ExprKind::kTernary:
      return (expr.condition && ExprHasSystemCall(*expr.condition)) ||
             (expr.then_expr && ExprHasSystemCall(*expr.then_expr)) ||
             (expr.else_expr && ExprHasSystemCall(*expr.else_expr));
    case ExprKind::kSelect:
      return (expr.base && ExprHasSystemCall(*expr.base)) ||
             (expr.msb_expr && ExprHasSystemCall(*expr.msb_expr)) ||
             (expr.lsb_expr && ExprHasSystemCall(*expr.lsb_expr));
    case ExprKind::kIndex:
      return (expr.base && ExprHasSystemCall(*expr.base)) ||
             (expr.index && ExprHasSystemCall(*expr.index));
    case ExprKind::kConcat:
      if (expr.repeat_expr && ExprHasSystemCall(*expr.repeat_expr)) {
        return true;
      }
      for (const auto& element : expr.elements) {
        if (element && ExprHasSystemCall(*element)) {
          return true;
        }
      }
      return false;
    case ExprKind::kIdentifier:
    case ExprKind::kNumber:
    case ExprKind::kString:
      return false;
    case ExprKind::kCall:
      return !expr.ident.empty() && expr.ident.front() == '$' &&
             expr.ident != "$time";
  }
  return false;
}

bool StatementHasUnsupportedCall(const Statement& statement,
                                 std::string* name_out) {
  switch (statement.kind) {
    case StatementKind::kAssign: {
      const auto& assign = statement.assign;
      if (assign.lhs_index && ExprHasUnsupportedCall(*assign.lhs_index, name_out)) {
        return true;
      }
      for (const auto& idx : assign.lhs_indices) {
        if (idx && ExprHasUnsupportedCall(*idx, name_out)) {
          return true;
        }
      }
      if (assign.lhs_msb_expr &&
          ExprHasUnsupportedCall(*assign.lhs_msb_expr, name_out)) {
        return true;
      }
      if (assign.lhs_lsb_expr &&
          ExprHasUnsupportedCall(*assign.lhs_lsb_expr, name_out)) {
        return true;
      }
      if (assign.rhs && ExprHasUnsupportedCall(*assign.rhs, name_out)) {
        return true;
      }
      if (assign.delay && ExprHasUnsupportedCall(*assign.delay, name_out)) {
        return true;
      }
      return false;
    }
    case StatementKind::kIf:
      if (statement.condition &&
          ExprHasUnsupportedCall(*statement.condition, name_out)) {
        return true;
      }
      for (const auto& stmt : statement.then_branch) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      for (const auto& stmt : statement.else_branch) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kBlock:
      for (const auto& stmt : statement.block) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kCase:
      if (statement.case_expr &&
          ExprHasUnsupportedCall(*statement.case_expr, name_out)) {
        return true;
      }
      for (const auto& item : statement.case_items) {
        for (const auto& label : item.labels) {
          if (label && ExprHasUnsupportedCall(*label, name_out)) {
            return true;
          }
        }
        for (const auto& stmt : item.body) {
          if (StatementHasUnsupportedCall(stmt, name_out)) {
            return true;
          }
        }
      }
      for (const auto& stmt : statement.default_branch) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kFor:
      if (statement.for_init_rhs &&
          ExprHasUnsupportedCall(*statement.for_init_rhs, name_out)) {
        return true;
      }
      if (statement.for_condition &&
          ExprHasUnsupportedCall(*statement.for_condition, name_out)) {
        return true;
      }
      if (statement.for_step_rhs &&
          ExprHasUnsupportedCall(*statement.for_step_rhs, name_out)) {
        return true;
      }
      for (const auto& stmt : statement.for_body) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kWhile:
      if (statement.while_condition &&
          ExprHasUnsupportedCall(*statement.while_condition, name_out)) {
        return true;
      }
      for (const auto& stmt : statement.while_body) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kRepeat:
      if (statement.repeat_count &&
          ExprHasUnsupportedCall(*statement.repeat_count, name_out)) {
        return true;
      }
      for (const auto& stmt : statement.repeat_body) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kDelay:
      if (statement.delay &&
          ExprHasUnsupportedCall(*statement.delay, name_out)) {
        return true;
      }
      for (const auto& stmt : statement.delay_body) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kEventControl:
      if (!statement.event_items.empty()) {
        for (const auto& item : statement.event_items) {
          if (item.expr &&
              ExprHasUnsupportedCall(*item.expr, name_out)) {
            return true;
          }
        }
      } else if (statement.event_expr &&
                 ExprHasUnsupportedCall(*statement.event_expr, name_out)) {
        return true;
      }
      for (const auto& stmt : statement.event_body) {
        if (StatementHasUnsupportedCall(stmt, name_out)) {
          return true;
        }
      }
      return false;
    case StatementKind::kEventTrigger:
    case StatementKind::kWait:
    case StatementKind::kForever:
    case StatementKind::kFork:
    case StatementKind::kDisable:
    case StatementKind::kTaskCall:
    case StatementKind::kForce:
    case StatementKind::kRelease:
      return false;
  }
  return false;
}

bool ValidateNoFunctionCalls(const Module& module, Diagnostics* diagnostics) {
  std::string call_name;
  for (const auto& assign : module.assigns) {
    if (assign.rhs && ExprHasUnsupportedCall(*assign.rhs, &call_name)) {
      diagnostics->Add(Severity::kError,
                       "function call '" + call_name +
                           "' not supported in runtime expressions");
      return false;
    }
  }
  for (const auto& sw : module.switches) {
    if (sw.control && ExprHasUnsupportedCall(*sw.control, &call_name)) {
      diagnostics->Add(Severity::kError,
                       "function call '" + call_name +
                           "' not supported in runtime expressions");
      return false;
    }
    if (sw.control_n && ExprHasUnsupportedCall(*sw.control_n, &call_name)) {
      diagnostics->Add(Severity::kError,
                       "function call '" + call_name +
                           "' not supported in runtime expressions");
      return false;
    }
  }
  for (const auto& block : module.always_blocks) {
    for (const auto& stmt : block.statements) {
      if (StatementHasUnsupportedCall(stmt, &call_name)) {
        diagnostics->Add(Severity::kError,
                         "function call '" + call_name +
                             "' not supported in runtime expressions");
        return false;
      }
    }
  }
  for (const auto& task : module.tasks) {
    for (const auto& stmt : task.body) {
      if (StatementHasUnsupportedCall(stmt, &call_name)) {
        diagnostics->Add(Severity::kError,
                         "function call '" + call_name +
                             "' not supported in runtime expressions");
        return false;
      }
    }
  }
  return true;
}

void CollectAssignedSignalsNoIndex(const Statement& statement,
                                   std::unordered_set<std::string>* out) {
  switch (statement.kind) {
    case StatementKind::kAssign:
      if (!statement.assign.lhs_index &&
          statement.assign.lhs_indices.empty() &&
          !statement.assign.lhs_has_range) {
        out->insert(statement.assign.lhs);
      }
      break;
    case StatementKind::kIf:
      for (const auto& stmt : statement.then_branch) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      for (const auto& stmt : statement.else_branch) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kBlock:
      for (const auto& stmt : statement.block) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kCase:
      for (const auto& item : statement.case_items) {
        for (const auto& stmt : item.body) {
          CollectAssignedSignalsNoIndex(stmt, out);
        }
      }
      for (const auto& stmt : statement.default_branch) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kFor:
      for (const auto& stmt : statement.for_body) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kWhile:
      for (const auto& stmt : statement.while_body) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kRepeat:
      for (const auto& stmt : statement.repeat_body) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kDelay:
      for (const auto& stmt : statement.delay_body) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kEventControl:
      for (const auto& stmt : statement.event_body) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kWait:
      for (const auto& stmt : statement.wait_body) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kForever:
      for (const auto& stmt : statement.forever_body) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kFork:
      for (const auto& stmt : statement.fork_branches) {
        CollectAssignedSignalsNoIndex(stmt, out);
      }
      break;
    case StatementKind::kDisable:
    case StatementKind::kTaskCall:
    case StatementKind::kEventTrigger:
    case StatementKind::kForce:
    case StatementKind::kRelease:
      break;
  }
}

void CollectIdentifiers(const Expr& expr,
                        std::unordered_set<std::string>* out) {
  switch (expr.kind) {
    case ExprKind::kIdentifier:
      out->insert(expr.ident);
      return;
    case ExprKind::kNumber:
      return;
    case ExprKind::kString:
      return;
    case ExprKind::kUnary:
      if (expr.operand) {
        CollectIdentifiers(*expr.operand, out);
      }
      return;
    case ExprKind::kBinary:
      if (expr.lhs) {
        CollectIdentifiers(*expr.lhs, out);
      }
      if (expr.rhs) {
        CollectIdentifiers(*expr.rhs, out);
      }
      return;
    case ExprKind::kTernary:
      if (expr.condition) {
        CollectIdentifiers(*expr.condition, out);
      }
      if (expr.then_expr) {
        CollectIdentifiers(*expr.then_expr, out);
      }
      if (expr.else_expr) {
        CollectIdentifiers(*expr.else_expr, out);
      }
      return;
    case ExprKind::kSelect:
      if (expr.base) {
        CollectIdentifiers(*expr.base, out);
      }
      if (expr.msb_expr) {
        CollectIdentifiers(*expr.msb_expr, out);
      }
      if (expr.lsb_expr) {
        CollectIdentifiers(*expr.lsb_expr, out);
      }
      return;
    case ExprKind::kIndex:
      if (expr.base) {
        CollectIdentifiers(*expr.base, out);
      }
      if (expr.index) {
        CollectIdentifiers(*expr.index, out);
      }
      return;
    case ExprKind::kCall:
      for (const auto& arg : expr.call_args) {
        CollectIdentifiers(*arg, out);
      }
      return;
    case ExprKind::kConcat:
      for (const auto& element : expr.elements) {
        CollectIdentifiers(*element, out);
      }
      return;
  }
}

struct SignalRef {
  std::string name;
  bool has_range = false;
  int lo = 0;
  int hi = 0;
};

void CollectSignalRefs(const Expr& expr, const ParamBindings& params,
                       std::vector<SignalRef>* out) {
  if (!out) {
    return;
  }
  switch (expr.kind) {
    case ExprKind::kIdentifier:
      out->push_back(SignalRef{expr.ident, false, 0, 0});
      return;
    case ExprKind::kSelect: {
      bool added = false;
      if (expr.base && expr.base->kind == ExprKind::kIdentifier) {
        int64_t msb = expr.msb;
        int64_t lsb = expr.lsb;
        bool ok = true;
        if (expr.msb_expr) {
          ok = TryEvalConstExprWithParams(*expr.msb_expr, params, &msb);
        }
        if (expr.has_range) {
          if (expr.lsb_expr) {
            ok = ok && TryEvalConstExprWithParams(*expr.lsb_expr, params, &lsb);
          } else {
            lsb = msb;
          }
        } else {
          lsb = msb;
        }
        if (ok) {
          int lo = static_cast<int>(std::min(msb, lsb));
          int hi = static_cast<int>(std::max(msb, lsb));
          out->push_back(SignalRef{expr.base->ident, true, lo, hi});
        } else {
          out->push_back(SignalRef{expr.base->ident, false, 0, 0});
        }
        added = true;
      }
      if (!added && expr.base) {
        CollectSignalRefs(*expr.base, params, out);
      }
      if (expr.msb_expr) {
        CollectSignalRefs(*expr.msb_expr, params, out);
      }
      if (expr.lsb_expr) {
        CollectSignalRefs(*expr.lsb_expr, params, out);
      }
      return;
    }
    case ExprKind::kIndex: {
      bool added = false;
      if (expr.base && expr.base->kind == ExprKind::kIdentifier &&
          expr.index) {
        int64_t index = 0;
        if (TryEvalConstExprWithParams(*expr.index, params, &index)) {
          out->push_back(
              SignalRef{expr.base->ident, true, static_cast<int>(index),
                        static_cast<int>(index)});
        } else {
          out->push_back(SignalRef{expr.base->ident, false, 0, 0});
        }
        added = true;
      }
      if (!added && expr.base) {
        CollectSignalRefs(*expr.base, params, out);
      }
      if (expr.index) {
        CollectSignalRefs(*expr.index, params, out);
      }
      return;
    }
    case ExprKind::kUnary:
      if (expr.operand) {
        CollectSignalRefs(*expr.operand, params, out);
      }
      return;
    case ExprKind::kBinary:
      if (expr.lhs) {
        CollectSignalRefs(*expr.lhs, params, out);
      }
      if (expr.rhs) {
        CollectSignalRefs(*expr.rhs, params, out);
      }
      return;
    case ExprKind::kTernary:
      if (expr.condition) {
        CollectSignalRefs(*expr.condition, params, out);
      }
      if (expr.then_expr) {
        CollectSignalRefs(*expr.then_expr, params, out);
      }
      if (expr.else_expr) {
        CollectSignalRefs(*expr.else_expr, params, out);
      }
      return;
    case ExprKind::kCall:
      for (const auto& arg : expr.call_args) {
        CollectSignalRefs(*arg, params, out);
      }
      return;
    case ExprKind::kConcat:
      for (const auto& element : expr.elements) {
        CollectSignalRefs(*element, params, out);
      }
      return;
    case ExprKind::kNumber:
      return;
    case ExprKind::kString:
      return;
  }
}

bool ValidateSingleDrivers(const Module& flat, Diagnostics* diagnostics,
                           bool allow_multi_driver) {
  struct Range {
    int lo = 0;
    int hi = 0;
  };
  auto is_wire = [&](const std::string& name) -> bool {
    const Net* net = FindNet(flat, name);
    if (!net) {
      return true;
    }
    return net->type != NetType::kReg;
  };
  std::unordered_map<std::string, std::string> drivers;
  std::unordered_map<std::string, std::vector<Range>> partial_ranges;
  for (const auto& assign : flat.assigns) {
    if (!assign.lhs_has_range) {
      bool can_multi = allow_multi_driver && is_wire(assign.lhs);
      if (drivers.count(assign.lhs) > 0 || partial_ranges.count(assign.lhs) > 0) {
        if (!can_multi || drivers[assign.lhs] == "always" ||
            partial_ranges.count(assign.lhs) > 0) {
          diagnostics->Add(Severity::kError,
                           "multiple drivers for signal '" + assign.lhs + "'");
          return false;
        }
      }
      drivers[assign.lhs] = "assign";
      continue;
    }
    bool can_multi = allow_multi_driver && is_wire(assign.lhs);
    if (drivers.count(assign.lhs) > 0) {
      if (!can_multi || drivers[assign.lhs] == "always") {
        diagnostics->Add(Severity::kError,
                         "multiple drivers for signal '" + assign.lhs + "'");
        return false;
      }
    }
    int lo = std::min(assign.lhs_msb, assign.lhs_lsb);
    int hi = std::max(assign.lhs_msb, assign.lhs_lsb);
    auto& ranges = partial_ranges[assign.lhs];
    if (!can_multi) {
      for (const auto& range : ranges) {
        if (hi >= range.lo && lo <= range.hi) {
          diagnostics->Add(Severity::kError,
                           "overlapping drivers for signal '" + assign.lhs +
                               "' (" + std::to_string(lo) + ":" +
                               std::to_string(hi) + " overlaps " +
                               std::to_string(range.lo) + ":" +
                               std::to_string(range.hi) + ")");
          return false;
        }
      }
    }
    ranges.push_back(Range{lo, hi});
  }

  auto is_reg = [&](const std::string& name) -> bool {
    const Net* net = FindNet(flat, name);
    if (!net) {
      return false;
    }
    return net->type == NetType::kReg;
  };
  for (const auto& block : flat.always_blocks) {
    std::unordered_set<std::string> block_drives;
    for (const auto& stmt : block.statements) {
      CollectAssignedSignalsNoIndex(stmt, &block_drives);
    }
    for (const auto& name : block_drives) {
      if (drivers.count(name) > 0 || partial_ranges.count(name) > 0) {
        auto driver_it = drivers.find(name);
        if ((driver_it != drivers.end() && driver_it->second == "assign") ||
            partial_ranges.count(name) > 0) {
          diagnostics->Add(Severity::kError,
                           "multiple drivers for signal '" + name + "'");
          return false;
        }
        if (!is_reg(name)) {
          diagnostics->Add(Severity::kError,
                           "multiple drivers for signal '" + name + "'");
          return false;
        }
      }
      drivers[name] = "always";
    }
  }
  return true;
}

bool ValidateSwitches(const Module& flat, Diagnostics* diagnostics) {
  for (const auto& sw : flat.switches) {
    int a_width = SignalWidth(flat, sw.a);
    if (a_width <= 0) {
      diagnostics->Add(Severity::kError,
                       "unknown switch terminal '" + sw.a + "'");
      return false;
    }
    int b_width = SignalWidth(flat, sw.b);
    if (b_width <= 0) {
      diagnostics->Add(Severity::kError,
                       "unknown switch terminal '" + sw.b + "'");
      return false;
    }
    a_width = sw.a_bit ? 1 : a_width;
    b_width = sw.b_bit ? 1 : b_width;
    if (a_width != b_width) {
      diagnostics->Add(Severity::kError,
                       "switch terminals '" + sw.a + "' and '" + sw.b +
                           "' must have matching widths");
      return false;
    }
  }
  return true;
}

}  // namespace

std::vector<std::vector<size_t>> AssignReaders(const Module& flat) {
  const size_t count = flat.assigns.size();
  struct AssignInfo {
    size_t index = 0;
    bool has_range = false;
    int lo = 0;
    int hi = 0;
  };
  std::unordered_map<std::string, std::vector<AssignInfo>> lhs_map;
  lhs_map.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    const auto& assign = flat.assigns[i];
    AssignInfo info;
    info.index = i;
    info.has_range = assign.lhs_has_range;
    if (assign.lhs_has_range) {
      info.lo = std::min(assign.lhs_msb, assign.lhs_lsb);
      info.hi = std::max(assign.lhs_msb, assign.lhs_lsb);
    }
    lhs_map[assign.lhs].push_back(info);
  }

  std::vector<std::vector<size_t>> edges(count);
  ParamBindings empty_params;
  for (size_t i = 0; i < count; ++i) {
    const auto& assign = flat.assigns[i];
    if (!assign.rhs) {
      continue;
    }
    std::vector<SignalRef> deps;
    CollectSignalRefs(*assign.rhs, empty_params, &deps);
    std::unordered_set<size_t> seen;
    for (const auto& dep : deps) {
      auto it = lhs_map.find(dep.name);
      if (it == lhs_map.end()) {
        continue;
      }
      for (const auto& driver : it->second) {
        if (dep.has_range && driver.has_range) {
          if (dep.hi < driver.lo || dep.lo > driver.hi) {
            continue;
          }
        }
        if (!seen.insert(driver.index).second) {
          continue;
        }
        edges[driver.index].push_back(i);
      }
    }
  }
  return edges;
}

namespace {

bool ValidateCombinationalAcyclic(const Module& flat,
                                  Diagnostics* diagnostics) {
  const size_t count = flat.assigns.size();
  if (count == 0) {
    return true;
  }
  const std::vector<std::vector<size_t>> edges = AssignReaders(flat);
  std::vector<int> indegree(count, 0);
  for (const auto& readers : edges) {
    for (size_t reader : readers) {
      indegree[reader]++;
    }
  }

  std::queue<size_t> ready;
  for (size_t i = 0; i < count; ++i) {
    if (indegree[i] == 0) {
      ready.push(i);
    }
  }

  size_t visited = 0;
  while (!ready.empty()) {
    size_t node = ready.front();
    ready.pop();
    visited++;
    for (size_t next : edges[node]) {
      indegree[next]--;
      if (indegree[next] == 0) {
        ready.push(next);
      }
    }
  }

  if (visited != count) {
    bool has_explicit_cycle = false;
    std::vector<int> index(count, -1);
    std::vector<int> lowlink(count, -1);
    std::vector<bool> onstack(count, false);
    std::vector<size_t> stack;
    int current = 0;
    auto dfs = [&](auto&& self, size_t v) -> void {
      index[v] = current;
      lowlink[v] = current;
      current++;
      stack.push_back(v);
      onstack[v] = true;
      for (size_t w : edges[v]) {
        if (index[w] == -1) {
          self(self, w);
          lowlink[v] = std::min(lowlink[v], lowlink[w]);
        } else if (onstack[w]) {
          lowlink[v] = std::min(lowlink[v], index[w]);
        }
      }
      if (lowlink[v] != index[v]) {
        return;
      }
      std::vector<size_t> scc;
      while (!stack.empty()) {
        size_t w = stack.back();
        stack.pop_back();
        onstack[w] = false;
        scc.push_back(w);
        if (w == v) {
          break;
        }
      }
      bool is_cycle = scc.size() > 1;
      if (!is_cycle && scc.size() == 1) {
        size_t node = scc.front();
        for (size_t w : edges[node]) {
          if (w == node) {
            is_cycle = true;
            break;
          }
        }
      }
      if (!is_cycle) {
        return;
      }
      for (size_t node : scc) {
        if (!flat.assigns[node].is_implicit) {
          has_explicit_cycle = true;
          break;
        }
      }
    };
    for (size_t i = 0; i < count; ++i) {
      if (index[i] == -1) {
        dfs(dfs, i);
      }
    }
    if (has_explicit_cycle) {
      diagnostics->Add(Severity::kWarning,
                       "combinational cycle detected in continuous assigns");
    }
    return true;
  }
  return true;
}

void WarnNonblockingArrayWrites(const Module& flat,
                                Diagnostics* diagnostics) {
  std::unordered_set<std::string> warned;
  std::function<void(const Statement&)> walk;
  walk = [&](const Statement& stmt) {
    if (stmt.kind == StatementKind::kAssign) {
      if (stmt.assign.nonblocking &&
          (stmt.assign.lhs_index || !stmt.assign.lhs_indices.empty()) &&
          IsArrayNet(flat, stmt.assign.lhs, nullptr)) {
        if (warned.insert(stmt.assign.lhs).second) {
          diagnostics->Add(
              Severity::kWarning,
              "nonblocking array write to '" + stmt.assign.lhs +
                  "' requires mem/mem_next swap after tick");
        }
      }
      return;
    }
    if (stmt.kind == StatementKind::kIf) {
      for (const auto& inner : stmt.then_branch) {
        walk(inner);
      }
      for (const auto& inner : stmt.else_branch) {
        walk(inner);
      }
      return;
    }
    if (stmt.kind == StatementKind::kBlock) {
      for (const auto& inner : stmt.block) {
        walk(inner);
      }
      return;
    }
    if (stmt.kind == StatementKind::kCase) {
      for (const auto& item : stmt.case_items) {
        for (const auto& inner : item.body) {
          walk(inner);
        }
      }
      for (const auto& inner : stmt.default_branch) {
        walk(inner);
      }
    }
    if (stmt.kind == StatementKind::kFor) {
      for (const auto& inner : stmt.for_body) {
        walk(inner);
      }
    }
    if (stmt.kind == StatementKind::kWhile) {
      for (const auto& inner : stmt.while_body) {
        walk(inner);
      }
    }
    if (stmt.kind == StatementKind::kRepeat) {
      for (const auto& inner : stmt.repeat_body) {
        walk(inner);
      }
    }
  };
  for (const auto& block : flat.always_blocks) {
    for (const auto& stmt : block.statements) {
      walk(stmt);
    }
  }
}

/// Constant indexes outside of an array or a vector: what is written there is
/// lost, and what is read there is x.
class OutOfRange {
 public:
  explicit OutOfRange(Module* flat) : flat_(flat) {
    for (const auto& net : flat->nets) {
      nets_[net.name] = &net;
    }
  }

  void Run() {
    for (auto& assign : flat_->assigns) {
      Fix(&assign.rhs);
    }
    for (auto& block : flat_->always_blocks) {
      Statements(&block.statements);
    }
  }

 private:
  static bool Constant(const std::unique_ptr<Expr>& expr, int64_t* value) {
    return expr && gpga::EvalConstExpr(*expr, {}, value, nullptr);
  }

  /// `flat`: several dimensions have become one index.
  bool Outside(const Net& net, size_t dim, bool flat,
               const std::unique_ptr<Expr>& index, bool* unknown) const {
    int64_t value = 0;
    if (!index) {
      return false;
    }
    if (!Constant(index, &value)) {
      FourStateValue bits;
      if (gpga::EvalConstExpr4State(*index, {}, &bits, nullptr) &&
          bits.HasXorZ()) {
        *unknown = true;
        return true;
      }
      return false;
    }
    const int64_t size = flat && dim == 0 ? net.array_size
                         : !flat && dim < net.array_dims.size()
                             ? net.array_dims[dim].size
                             : std::max(net.width, 1);
    if (static_cast<uint64_t>(value) >= 0x80000000ull &&
        static_cast<uint64_t>(value) <= 0xFFFFFFFFull) {
      value -= 0x100000000ll;  // a 32-bit difference below zero
    }
    return value < 0 || value >= size;
  }

  void Fix(std::unique_ptr<Expr>* slot) {
    Expr* expr = slot->get();
    if (!expr) {
      return;
    }
    if (expr->kind == ExprKind::kIndex) {
      std::vector<Expr*> chain;
      Expr* base = expr;
      while (base && base->kind == ExprKind::kIndex) {
        chain.insert(chain.begin(), base);
        base = base->base.get();
      }
      auto it = base && base->kind == ExprKind::kIdentifier
                    ? nets_.find(base->ident)
                    : nets_.end();
      if (it != nets_.end() && !it->second->is_real) {
        const Net& net = *it->second;
        const bool flat =
            net.array_size > 0 && chain.size() < net.array_dims.size();
        for (size_t i = 0; i < chain.size(); ++i) {
          bool unknown = false;
          if (Outside(net, i, flat, chain[i]->index, &unknown)) {
            const bool element = chain.size() <= net.array_dims.size();
            *slot = MakeAllXExpr(element ? std::max(net.width, 1) : 1);
            return;
          }
        }
      }
    }
    for (auto* part :
         {&expr->operand, &expr->lhs, &expr->rhs, &expr->condition,
          &expr->then_expr, &expr->else_expr, &expr->index, &expr->msb_expr,
          &expr->lsb_expr, &expr->repeat_expr}) {
      Fix(part);
    }
    if (expr->kind != ExprKind::kIndex || expr->base->kind != ExprKind::kIndex) {
      if (expr->base && expr->kind != ExprKind::kSelect) {
        Fix(&expr->base);
      }
    }
    for (auto& element : expr->elements) {
      Fix(&element);
    }
    if (expr->kind == ExprKind::kCall && !expr->ident.empty() &&
        expr->ident[0] == '$') {
      return;  // may name its target
    }
    for (auto& arg : expr->call_args) {
      Fix(&arg);
    }
  }

  void Statements(std::vector<Statement>* statements) {
    for (auto& stmt : *statements) {
      SequentialAssign& assign = stmt.assign;
      if (stmt.kind == StatementKind::kAssign) {
        auto it = nets_.find(assign.lhs);
        if (it != nets_.end()) {
          bool lost = false;
          bool unknown = false;
          if (assign.lhs_index) {
            lost = Outside(*it->second, 0, it->second->array_dims.size() > 1,
                           assign.lhs_index, &unknown);
          }
          for (size_t i = 0; i < assign.lhs_indices.size(); ++i) {
            lost = lost ||
                   Outside(*it->second, i, false, assign.lhs_indices[i],
                           &unknown);
          }
          if (lost && !assign.delay) {
            stmt = Statement{};
            stmt.kind = StatementKind::kBlock;
            continue;
          }
        }
      }
      Fix(&assign.rhs);
      for (auto* slot :
           {&stmt.condition, &stmt.while_condition, &stmt.repeat_count,
            &stmt.wait_condition, &stmt.case_expr, &stmt.delay}) {
        Fix(slot);
      }
      if (stmt.kind == StatementKind::kTaskCall &&
          (stmt.task_name == "$display" || stmt.task_name == "$write" ||
           stmt.task_name == "$strobe")) {
        for (auto& arg : stmt.task_args) {
          Fix(&arg);
        }
      }
      for (auto* body :
           {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
            &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
            &stmt.forever_body, &stmt.fork_branches, &stmt.then_branch,
            &stmt.else_branch, &stmt.block, &stmt.default_branch}) {
        Statements(body);
      }
      for (auto& item : stmt.case_items) {
        Statements(&item.body);
      }
    }
  }

  Module* flat_;
  std::unordered_map<std::string, const Net*> nets_;
};

/// "always @(posedge c) $strobe(...)": the generators number the statements for
/// $strobe and $monitor in the module and find them in a process. An always
/// block reaches them as a copy, so such a one is written as a loop.
void AlwaysAsLoops(Module* flat) {
  std::function<bool(const std::vector<Statement>&)> later =
      [&](const std::vector<Statement>& statements) {
        for (const auto& stmt : statements) {
          if (stmt.kind == StatementKind::kTaskCall &&
              (stmt.task_name.find("strobe") != std::string::npos ||
               stmt.task_name.find("monitor") != std::string::npos)) {
            return true;
          }
          if (stmt.kind == StatementKind::kEventControl) {
            return true;  // "always @* begin a = b; @* c = d; end"
          }
          for (const auto* body :
               {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
                &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
                &stmt.forever_body, &stmt.fork_branches, &stmt.then_branch,
                &stmt.else_branch, &stmt.block, &stmt.default_branch}) {
            if (later(*body)) {
              return true;
            }
          }
          for (const auto& item : stmt.case_items) {
            if (later(item.body)) {
              return true;
            }
          }
        }
        return false;
      };
  for (auto& block : flat->always_blocks) {
    if (block.edge == EdgeKind::kInitial) {
      continue;
    }
    const bool vector = block.edge != EdgeKind::kCombinational &&
                        SignalWidth(*flat, block.clock) > 1;
    if (!vector && !later(block.statements)) {
      continue;
    }
    Statement wait;
    wait.kind = StatementKind::kEventControl;
    wait.event_edge = EventEdgeKind::kAny;
    if (block.edge != EdgeKind::kCombinational) {
      wait.event_edge = block.edge == EdgeKind::kPosedge
                            ? EventEdgeKind::kPosedge
                            : EventEdgeKind::kNegedge;
      wait.event_expr = MakeIdentifierExpr(block.clock);
    }
    wait.event_body = std::move(block.statements);
    Statement forever;
    forever.kind = StatementKind::kForever;
    forever.forever_body.push_back(std::move(wait));
    block.statements.clear();
    block.statements.push_back(std::move(forever));
    block.edge = EdgeKind::kInitial;
    block.sensitivity.clear();
  }
}

/// "p[i +: 3] = a;" where i may be such that only a part of the three bits
/// exists: those are written, and read, all the same.
class PartsOverTheEdge {
 public:
  explicit PartsOverTheEdge(Module* flat) : flat_(flat) {}

  void Run() {
    for (auto& assign : flat_->assigns) {
      Reads(&assign.rhs);
    }
    for (auto& block : flat_->always_blocks) {
      Statements(&block.statements);
    }
    for (auto& net : added_) {
      flat_->nets.push_back(std::move(net));
    }
  }

 private:
  using ExprPtr = std::unique_ptr<Expr>;

  static ExprPtr Number(int64_t value) {
    return MakeNumberExprSignedWidth(value, 32);
  }

  /// Can `index` be negative? Unsigned names cannot, differences can.
  bool MayBeNegative(const Expr& index) const {
    if (gpga::EvalConstExpr(index, {}, nullptr_value(), nullptr)) {
      return false;
    }
    if (index.kind == ExprKind::kIdentifier) {
      return SignalSigned(*flat_, index.ident);
    }
    if (index.kind == ExprKind::kNumber) {
      return false;
    }
    if (index.kind == ExprKind::kBinary) {
      if (index.op == '-') {
        return true;
      }
      if (index.op == '+' || index.op == '*' || index.op == 'l' ||
          index.op == 'r' || index.op == '/' || index.op == '%') {
        return MayBeNegative(*index.lhs) ||
               (index.op != 'l' && index.op != 'r' &&
                MayBeNegative(*index.rhs));
      }
      return false;
    }
    if (index.kind == ExprKind::kUnary) {
      return index.unary_op == '-' || index.unary_op == '~' ||
             index.unary_op == 'S' ||
             (index.unary_op == 'K' && index.is_signed);
    }
    if (index.kind == ExprKind::kTernary) {
      return MayBeNegative(*index.then_expr) || MayBeNegative(*index.else_expr);
    }
    return false;
  }

  static int64_t* nullptr_value() {
    static int64_t ignored = 0;
    return &ignored;
  }

  void Reads(ExprPtr* slot) {
    Expr* expr = slot->get();
    if (!expr) {
      return;
    }
    for (auto* part :
         {&expr->operand, &expr->lhs, &expr->rhs, &expr->condition,
          &expr->then_expr, &expr->else_expr, &expr->base, &expr->index,
          &expr->repeat_expr}) {
      Reads(part);
    }
    for (auto& element : expr->elements) {
      Reads(&element);
    }
    if (expr->kind == ExprKind::kCall && !expr->ident.empty() &&
        expr->ident[0] == '$' && expr->ident != "$signed" &&
        expr->ident != "$unsigned") {
      return;
    }
    for (auto& arg : expr->call_args) {
      Reads(&arg);
    }
    if (expr->kind != ExprKind::kSelect || !expr->indexed_range ||
        !expr->base || expr->base->kind != ExprKind::kIdentifier ||
        !expr->lsb_expr || expr->indexed_width <= 1 ||
        !MayBeNegative(*expr->lsb_expr)) {
      return;
    }
    const Net* net = FindNet(*flat_, expr->base->ident);
    if (!net || net->array_size > 0 || net->is_real) {
      return;
    }
    const int width = expr->indexed_width;
    auto low = [&] { return gpga::CloneExpr(*expr->lsb_expr); };
    auto wide = std::make_unique<Expr>();  // {p, xxx} >> (i + 3)
    wide->kind = ExprKind::kConcat;
    wide->elements.push_back(gpga::CloneExpr(*expr->base));
    wide->elements.push_back(MakeAllXExpr(width));
    ExprPtr moved = MakeCastExpr(
        MakeBinaryExpr('r', std::move(wide),
                       MakeUnaryExpr('U', MakeBinaryExpr('+', low(),
                                                         Number(width)))),
        width, false);
    ExprPtr below = MakeTernaryExpr(
        MakeBinaryExpr('<', Signed32(low()), Number(-width)),
        MakeAllXExpr(width), std::move(moved));
    ExprPtr negative = MakeBinaryExpr('<', Signed32(low()), Number(0));
    ExprPtr usual = std::move(*slot);
    *slot = MakeTernaryExpr(std::move(negative), std::move(below),
                            std::move(usual));
  }

  static ExprPtr Signed32(ExprPtr value) {
    return MakeCastExpr(std::move(value), 32, true);
  }

  std::string AddNet(const char* what, int width) {
    Net net;
    net.type = NetType::kReg;
    net.name = "__gpga_held_" + std::string(what) + std::to_string(count_++);
    net.width = width;
    added_.push_back(net);
    return added_.back().name;
  }

  static Statement Set(const std::string& name, ExprPtr value) {
    Statement stmt;
    stmt.kind = StatementKind::kAssign;
    stmt.assign.lhs = name;
    stmt.assign.rhs = std::move(value);
    stmt.assign.nonblocking = false;
    return stmt;
  }

  /// The largest number that an expression of plain names can have.
  uint64_t Most(const Expr& index) const {
    if (index.kind == ExprKind::kIdentifier) {
      const int width = SignalWidth(*flat_, index.ident);
      return width >= 32 || width <= 0 ? ~0ull : MaskForWidth64(width);
    }
    int64_t value = 0;
    if (gpga::EvalConstExpr(index, {}, &value, nullptr)) {
      return value < 0 ? ~0ull : static_cast<uint64_t>(value);
    }
    if (index.kind == ExprKind::kBinary &&
        (index.op == '*' || index.op == '+')) {
      const uint64_t a = Most(*index.lhs);
      const uint64_t b = Most(*index.rhs);
      if (a > 0xFFFFFFFFull || b > 0xFFFFFFFFull) {
        return ~0ull;
      }
      return index.op == '*' ? a * b : a + b;
    }
    return ~0ull;
  }

  void Statements(std::vector<Statement>* statements) {
    for (auto& stmt : *statements) {
      for (auto* slot :
           {&stmt.assign.rhs, &stmt.condition, &stmt.while_condition,
            &stmt.repeat_count, &stmt.wait_condition, &stmt.case_expr}) {
        Reads(slot);
      }
      if (stmt.kind == StatementKind::kTaskCall) {
        for (auto& arg : stmt.task_args) {
          Reads(&arg);
        }
      }
      for (auto* body :
           {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
            &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
            &stmt.forever_body, &stmt.fork_branches, &stmt.then_branch,
            &stmt.else_branch, &stmt.block, &stmt.default_branch}) {
        Statements(body);
      }
      for (auto& item : stmt.case_items) {
        Statements(&item.body);
      }
      Write(&stmt);
    }
  }

  void Write(Statement* stmt) {
    SequentialAssign& assign = stmt->assign;
    if (stmt->kind != StatementKind::kAssign || !assign.lhs_indexed_range ||
        !assign.lhs_lsb_expr || assign.lhs_index ||
        !assign.lhs_indices.empty() || assign.delay || !assign.rhs) {
      return;
    }
    const Net* net = FindNet(*flat_, assign.lhs);
    const int width = assign.lhs_indexed_width;
    int64_t ignored = 0;
    if (!net || net->array_size > 0 || net->is_real || width <= 1 ||
        gpga::EvalConstExpr(*assign.lhs_lsb_expr, {}, &ignored, nullptr) ||
        (net->width >= width &&
         Most(*assign.lhs_lsb_expr) <=
             static_cast<uint64_t>(net->width - width))) {
      return;
    }
    const std::string value = AddNet("part", width);
    const std::string low = AddNet("low", 32);
    std::vector<Statement> all;
    all.push_back(Set(value, std::move(assign.rhs)));
    all.push_back(Set(low, std::move(assign.lhs_lsb_expr)));
    Statement choose;
    choose.kind = StatementKind::kIf;
    choose.condition = MakeBinaryExpr(
        'L', MakeIdentifierExpr(low),
        MakeUnaryExpr('U', Number(net->width - width)));
    for (int bit = 0; bit < width; ++bit) {
      Statement one;
      one.kind = StatementKind::kAssign;
      one.assign.lhs = assign.lhs;
      one.assign.nonblocking = assign.nonblocking;
      one.assign.lhs_index = MakeBinaryExpr('+', MakeIdentifierExpr(low),
                                            MakeUnaryExpr('U', Number(bit)));
      one.assign.rhs = MakeRangeSelectExpr(MakeIdentifierExpr(value), bit, bit);
      one.assign.rhs->has_range = false;
      choose.else_branch.push_back(std::move(one));
    }
    Statement inside;
    inside.kind = StatementKind::kAssign;
    inside.assign = std::move(assign);
    inside.assign.rhs = MakeIdentifierExpr(value);
    inside.assign.lhs_lsb_expr = MakeIdentifierExpr(low);
    inside.assign.lhs_msb_expr = MakeBinaryExpr(
        '+', MakeIdentifierExpr(low), MakeUnaryExpr('U', Number(width - 1)));
    if (net->width >= width) {
      choose.then_branch.push_back(std::move(inside));
      all.push_back(std::move(choose));
    } else {
      for (auto& one : choose.else_branch) {
        all.push_back(std::move(one));
      }
    }
    *stmt = Statement{};
    stmt->kind = StatementKind::kBlock;
    stmt->block = std::move(all);
  }

  Module* flat_;
  std::vector<Net> added_;
  int count_ = 0;
};

/// "wire [7:0] w [0:3]; assign w[2] = a;": every element that something drives
/// is a wire of its own, with all that wires can do, and the array, which can
/// be read with any index, is a copy of them.
std::unique_ptr<Expr> MakeFloating(int width);

void SplitWireArrays(Module* flat, bool four_state) {
  std::unordered_map<std::string, size_t> arrays;
  for (size_t i = 0; i < flat->nets.size(); ++i) {
    if (flat->nets[i].array_size > 0 && flat->nets[i].type != NetType::kReg) {
      arrays[flat->nets[i].name] = i;
    }
  }
  if (arrays.empty()) {
    return;
  }
  std::unordered_set<std::string> made;
  std::vector<AlwaysBlock> copies;
  for (auto& assign : flat->assigns) {
    auto it = arrays.find(assign.lhs);
    if (it == arrays.end() || assign.lhs_elements.empty()) {
      continue;
    }
    const Net array = flat->nets[it->second];
    std::string name = assign.lhs + "__gpga_e";
    bool inside = assign.lhs_elements.size() == array.array_dims.size();
    for (size_t i = 0; i < assign.lhs_elements.size(); ++i) {
      int64_t value = 0;
      inside = inside &&
               gpga::EvalConstExpr(*assign.lhs_elements[i], {}, &value,
                                   nullptr) &&
               value >= 0 && value < array.array_dims[i].size;
      name += (value < 0 ? "_m" : "_") + std::to_string(std::abs(value));
    }
    if (made.insert(name).second) {
      Net wire = array;
      wire.name = name;
      wire.array_size = 0;
      wire.array_dims.clear();
      flat->nets.push_back(std::move(wire));
      if (inside) {
        AlwaysBlock copy;
        copy.edge = EdgeKind::kCombinational;
        copy.sensitivity = "*";
        copy.is_synthesized = true;
        Statement stmt;
        stmt.kind = StatementKind::kAssign;
        stmt.assign.lhs = assign.lhs;
        if (assign.lhs_elements.size() == 1) {
          stmt.assign.lhs_index = gpga::CloneExpr(*assign.lhs_elements[0]);
        } else {
          for (const auto& element : assign.lhs_elements) {
            stmt.assign.lhs_indices.push_back(gpga::CloneExpr(*element));
          }
        }
        stmt.assign.rhs = MakeIdentifierExpr(name);
        stmt.assign.nonblocking = false;
        copy.statements.push_back(std::move(stmt));
        copies.push_back(std::move(copy));
      }
    }
    assign.lhs = name;
    assign.lhs_elements.clear();
  }
  // Elements that nobody drives float.
  if (four_state) {
    AlwaysBlock start;
    start.edge = EdgeKind::kInitial;
    start.is_decl_init = true;
    Net counter;
    counter.type = NetType::kReg;
    counter.name = "__gpga_held_element";
    counter.width = 32;
    for (const auto& entry : arrays) {
      const Net& array = flat->nets[entry.second];
      if (array.is_real) {
        continue;
      }
      auto set = [](const std::string& name, std::unique_ptr<Expr> value) {
        Statement stmt;
        stmt.kind = StatementKind::kAssign;
        stmt.assign.lhs = name;
        stmt.assign.rhs = std::move(value);
        stmt.assign.nonblocking = false;
        return stmt;
      };
      Statement loop;
      loop.kind = StatementKind::kWhile;
      loop.while_condition = MakeBinaryExpr(
          '<', MakeIdentifierExpr(counter.name),
          MakeNumberExprWidth(static_cast<uint64_t>(array.array_size), 32));
      Statement floats = set(array.name, MakeFloating(array.width));
      floats.assign.lhs_index = MakeIdentifierExpr(counter.name);
      loop.while_body.push_back(std::move(floats));
      loop.while_body.push_back(
          set(counter.name,
              MakeBinaryExpr('+', MakeIdentifierExpr(counter.name),
                             MakeNumberExprWidth(1u, 32))));
      start.statements.push_back(
          set(counter.name, MakeNumberExprWidth(0u, 32)));
      start.statements.push_back(std::move(loop));
    }
    if (!start.statements.empty()) {
      flat->nets.push_back(std::move(counter));
      flat->always_blocks.insert(flat->always_blocks.begin(), std::move(start));
    }
  }
  // "w[2]" is the wire itself; only other indexes ask the array.
  std::function<void(std::unique_ptr<Expr>*)> direct =
      [&](std::unique_ptr<Expr>* slot) {
        Expr* expr = slot->get();
        if (!expr) {
          return;
        }
        if (expr->kind == ExprKind::kIndex) {
          std::vector<const Expr*> chain;
          const Expr* base = expr;
          while (base && base->kind == ExprKind::kIndex) {
            chain.insert(chain.begin(), base->index.get());
            base = base->base.get();
          }
          if (base && base->kind == ExprKind::kIdentifier &&
              arrays.count(base->ident) > 0) {
            std::string name = base->ident + "__gpga_e";
            const auto& dims = flat->nets[arrays[base->ident]].array_dims;
            bool known = true;
            std::vector<int64_t> values;
            for (const auto* index : chain) {
              int64_t value = 0;
              known = known && index &&
                      gpga::EvalConstExpr(*index, {}, &value, nullptr) &&
                      value >= 0;
              values.push_back(value);
            }
            if (values.size() == 1) {  // several dimensions are one index
              for (size_t i = dims.size(); i-- > 1;) {
                values.insert(values.begin() + 1, values[0] % dims[i].size);
                values[0] /= dims[i].size;
              }
            }
            for (const int64_t value : values) {
              name += "_" + std::to_string(value);
            }
            if (known && made.count(name) > 0) {
              *slot = MakeIdentifierExpr(name);
              return;
            }
          }
        }
        for (auto* part :
             {&expr->operand, &expr->lhs, &expr->rhs, &expr->condition,
              &expr->then_expr, &expr->else_expr, &expr->base, &expr->index,
              &expr->msb_expr, &expr->lsb_expr, &expr->repeat_expr}) {
          direct(part);
        }
        for (auto& element : expr->elements) {
          direct(&element);
        }
        for (auto& arg : expr->call_args) {
          direct(&arg);
        }
      };
  for (auto& assign : flat->assigns) {
    direct(&assign.rhs);
  }
  std::function<void(std::vector<Statement>*)> walk =
      [&](std::vector<Statement>* statements) {
        for (auto& stmt : *statements) {
          for (auto* slot :
               {&stmt.assign.rhs, &stmt.assign.lhs_index, &stmt.assign.delay,
                &stmt.condition, &stmt.while_condition, &stmt.repeat_count,
                &stmt.wait_condition, &stmt.case_expr, &stmt.delay,
                &stmt.event_expr}) {
            direct(slot);
          }
          for (auto& item : stmt.event_items) {
            direct(&item.expr);
          }
          for (auto& arg : stmt.task_args) {
            direct(&arg);
          }
          for (auto* body :
               {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
                &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
                &stmt.forever_body, &stmt.fork_branches, &stmt.then_branch,
                &stmt.else_branch, &stmt.block, &stmt.default_branch}) {
            walk(body);
          }
          for (auto& item : stmt.case_items) {
            for (auto& label : item.labels) {
              direct(&label);
            }
            walk(&item.body);
          }
        }
      };
  for (auto& block : flat->always_blocks) {
    walk(&block.statements);
  }
  for (auto& copy : copies) {
    flat->always_blocks.push_back(std::move(copy));
  }
  for (const auto& entry : arrays) {
    flat->nets[entry.second].type = NetType::kReg;
  }
}

std::unique_ptr<Expr> MakeFloating(int width) {
  auto bit = std::make_unique<Expr>();
  bit->kind = ExprKind::kNumber;
  bit->z_bits = 1;
  bit->number_width = 1;
  bit->has_width = true;
  bit->has_base = true;
  bit->base_char = 'b';
  if (width == 1) {
    return bit;
  }
  auto all = std::make_unique<Expr>();
  all->kind = ExprKind::kConcat;
  all->elements.push_back(std::move(bit));
  all->repeat = width;
  return all;
}

Assign CopyDriver(const Assign& from) {
  Assign to;
  to.lhs = from.lhs;
  to.lhs_has_range = from.lhs_has_range;
  to.lhs_msb = from.lhs_msb;
  to.lhs_lsb = from.lhs_lsb;
  to.rhs = from.rhs ? gpga::CloneExpr(*from.rhs) : nullptr;
  to.strength0 = from.strength0;
  to.strength1 = from.strength1;
  to.has_strength = from.has_strength;
  to.is_implicit = from.is_implicit;
  to.is_derived = from.is_derived;
  to.origin_depth = from.origin_depth;
  to.delay = from.delay;
  to.is_mos = from.is_mos;
  to.is_resistive = from.is_resistive;
  return to;
}

/// Nets that switches join: whatever drives one of them drives the others as
/// well, for as long as the switches between them conduct. The strengths of the
/// drivers then decide as on any net.
void JoinSwitchedNets(Module* flat) {
  using Node = std::pair<std::string, int>;  // a bit; -1: the net as a whole
  struct Edge {
    Node to;
    std::shared_ptr<Expr> when;  // none: always
    bool resistive = false;
  };
  // A transistor that passes on a net with drivers of its own passes on how
  // strong they are; any other source is as strong as a gate.
  std::unordered_set<std::string> driven;
  for (const auto& assign : flat->assigns) {
    driven.insert(assign.lhs);
  }
  auto source_of = [&](const Assign& assign, std::string* name, int* bit) {
    if (!assign.is_mos || assign.delay || !assign.rhs ||
        assign.rhs->kind != ExprKind::kTernary) {
      return false;
    }
    const Expr& from = *assign.rhs->then_expr;
    *bit = -1;
    if (from.kind == ExprKind::kIdentifier) {
      *name = from.ident;
    } else if ((from.kind == ExprKind::kSelect && !from.has_range) ||
               from.kind == ExprKind::kIndex) {
      int64_t value = 0;
      const auto& index =
          from.kind == ExprKind::kIndex ? from.index : from.msb_expr;
      if (!from.base || from.base->kind != ExprKind::kIdentifier || !index ||
          !gpga::EvalConstExpr(*index, {}, &value, nullptr)) {
        return false;
      }
      *name = from.base->ident;
      *bit = static_cast<int>(value);
    } else {
      return false;
    }
    const Net* net = FindNet(*flat, *name);
    return net && net->type != NetType::kReg && net->array_size == 0 &&
           driven.count(*name) > 0;
  };
  auto truth = [](const Expr& control, bool inverted) {
    auto on = MakeUnaryExpr('!', gpga::CloneExpr(control));
    return inverted ? std::move(on) : MakeUnaryExpr('!', std::move(on));
  };
  auto bit_of = [](const std::shared_ptr<Expr>& bit) {
    return bit ? static_cast<int>(bit->number) : -1;
  };
  // Nets are taken apart only where a switch takes hold of single bits.
  bool by_bits = false;
  for (const auto& sw : flat->switches) {
    by_bits = by_bits || sw.a_bit || sw.b_bit;
  }
  bool any = !flat->switches.empty();
  for (auto& assign : flat->assigns) {
    std::string name;
    int bit = 0;
    if (source_of(assign, &name, &bit)) {
      any = true;
      by_bits = by_bits || bit >= 0 || assign.lhs_has_range;
    } else if (assign.is_mos) {
      assign.is_mos = false;
      if (assign.is_resistive) {
        assign.has_strength = true;
        assign.strength0 = assign.strength1 = Strength::kPull;
      }
    }
  }
  if (!any) {
    return;
  }
  std::map<Node, std::vector<Edge>> joined;
  std::unordered_set<std::string> nets;
  auto part = [&](const std::string& name, int bit) {
    auto expr = MakeIdentifierExpr(name);
    if (bit < 0) {
      return expr;
    }
    auto select = MakeRangeSelectExpr(std::move(expr), bit, bit);
    select->has_range = false;
    return select;
  };
  for (const auto& sw : flat->switches) {
    if (sw.kind == SwitchKind::kCmos) {  // from b to a only
      Assign assign;
      assign.lhs = sw.a;
      const int width = sw.a_bit ? 1 : SignalWidth(*flat, sw.a);
      if (sw.a_bit) {
        assign.lhs_has_range = true;
        assign.lhs_msb = assign.lhs_lsb = bit_of(sw.a_bit);
      }
      assign.rhs = MakeTernaryExpr(
          MakeBinaryExpr('O', truth(*sw.control, false),
                         truth(*sw.control_n, true)),
          part(sw.b, bit_of(sw.b_bit)), MakeFloating(width));
      flat->assigns.push_back(std::move(assign));
      continue;
    }
    std::shared_ptr<Expr> when;
    if (sw.kind != SwitchKind::kTran) {
      when = truth(*sw.control, sw.kind == SwitchKind::kTranif0);
    }
    const int width =
        sw.a_bit || sw.b_bit || !by_bits ? 1 : SignalWidth(*flat, sw.a);
    for (int i = 0; i < width; ++i) {
      const Node a{sw.a, sw.a_bit ? bit_of(sw.a_bit) : by_bits ? i : -1};
      const Node b{sw.b, sw.b_bit ? bit_of(sw.b_bit) : by_bits ? i : -1};
      joined[a].push_back(Edge{b, when, sw.is_resistive});
      joined[b].push_back(Edge{a, when, sw.is_resistive});
    }
    nets.insert(sw.a);
    nets.insert(sw.b);
  }
  flat->switches.clear();
  std::vector<Assign> kept;
  for (auto& assign : flat->assigns) {
    std::string name;
    int bit = 0;
    if (!source_of(assign, &name, &bit)) {
      kept.push_back(std::move(assign));
      continue;
    }
    const int target =
        assign.lhs_has_range ? assign.lhs_msb : by_bits ? 0 : -1;
    const Node from{name, bit >= 0 ? bit : by_bits ? 0 : -1};
    Edge edge{Node{assign.lhs, target}, truth(*assign.rhs->condition, false),
              assign.is_resistive};
    joined[from].push_back(std::move(edge));
    nets.insert(name);
  }
  flat->assigns = std::move(kept);
  auto weaker = [](Strength strength) {
    switch (strength) {
      case Strength::kSupply:
      case Strength::kStrong:
        return Strength::kPull;
      case Strength::kPull:
        return Strength::kWeak;
      default:
        return strength;
    }
  };
  std::vector<Assign> more;
  for (const auto& assign : flat->assigns) {
    if (nets.count(assign.lhs) == 0) {
      continue;
    }
    const int low = assign.lhs_has_range
                        ? std::min(assign.lhs_msb, assign.lhs_lsb)
                        : 0;
    const int width = assign.lhs_has_range
                          ? std::abs(assign.lhs_msb - assign.lhs_lsb) + 1
                          : SignalWidth(*flat, assign.lhs);
    for (int i = 0; i < (by_bits ? width : 1); ++i) {
      const Node start{assign.lhs, by_bits ? low + i : -1};
      if (joined.count(start) == 0) {
        continue;
      }
      // Every way through the switches, without passing a net twice.
      using Goal = std::pair<Node, bool>;  // and: through a resistive one
      std::map<Goal, std::unique_ptr<Expr>> reached;
      std::set<Goal> always;
      std::set<Node> passed = {start};
      std::function<void(const Node&, const Expr*, bool)> go =
          [&](const Node& from, const Expr* so_far, bool resistive) {
            for (const auto& edge : joined[from]) {
              const Goal goal{edge.to, resistive || edge.resistive};
              if (passed.count(edge.to) > 0 || always.count(goal) > 0) {
                continue;
              }
              std::unique_ptr<Expr> when =
                  so_far ? gpga::CloneExpr(*so_far) : nullptr;
              if (edge.when) {
                when = when ? MakeBinaryExpr('A', std::move(when),
                                             gpga::CloneExpr(*edge.when))
                            : gpga::CloneExpr(*edge.when);
              }
              passed.insert(edge.to);
              go(edge.to, when.get(), goal.second);
              passed.erase(edge.to);
              if (!when) {
                always.insert(goal);
                reached[goal] = nullptr;
              } else if (always.count(goal) == 0) {
                auto& known = reached[goal];
                known = known ? MakeBinaryExpr('O', std::move(known),
                                               std::move(when))
                              : std::move(when);
              }
            }
          };
      go(start, nullptr, false);
      for (auto& entry : reached) {
        const Node& node = entry.first.first;
        Assign copy = CopyDriver(assign);
        copy.lhs = node.first;
        if (entry.first.second) {
          copy.has_strength = true;
          copy.strength0 = weaker(copy.strength0);
          copy.strength1 = weaker(copy.strength1);
        }
        if (by_bits) {
          const bool whole = SignalWidth(*flat, copy.lhs) <= 1;
          copy.lhs_has_range = !whole;
          copy.lhs_msb = copy.lhs_lsb = whole ? 0 : node.second;
          if (width > 1) {
            copy.rhs = MakeRangeSelectExpr(
                MakeCastExpr(std::move(copy.rhs), width, false), i, i);
            copy.rhs->has_range = false;
          }
        }
        if (entry.second) {
          copy.rhs = MakeTernaryExpr(std::move(entry.second),
                                     std::move(copy.rhs),
                                     MakeFloating(by_bits ? 1 : width));
        }
        more.push_back(std::move(copy));
      }
    }
  }
  for (auto& assign : more) {
    flat->assigns.push_back(std::move(assign));
  }
}

/// "force w = a;" on a wire: whoever reads the wire, gates included, gets the
/// forced value as long as it holds.
void ForceWires(Module* flat) {
  std::unordered_map<std::string, std::pair<std::string, std::string>> forced;
  std::function<void(std::vector<Statement>*,
                     const std::function<void(Statement*)>&)>
      walk = [&](std::vector<Statement>* statements,
                 const std::function<void(Statement*)>& visit) {
        for (auto& stmt : *statements) {
          for (auto* body :
               {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
                &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
                &stmt.forever_body, &stmt.fork_branches, &stmt.then_branch,
                &stmt.else_branch, &stmt.block, &stmt.default_branch}) {
            walk(body, visit);
          }
          for (auto& item : stmt.case_items) {
            walk(&item.body, visit);
          }
          visit(&stmt);
        }
      };
  std::vector<std::string> order;
  auto find = [&](Statement* stmt) {
    if (stmt->kind != StatementKind::kForce || stmt->is_procedural ||
        forced.count(stmt->force_target) > 0) {
      return;
    }
    const Net* net = FindNet(*flat, stmt->force_target);
    if (net && net->type != NetType::kReg && net->array_size == 0) {
      const std::string base = "__gpga_force" + std::to_string(order.size());
      forced[net->name] = {base + "_on", base + "_value"};
      order.push_back(net->name);
    }
  };
  for (auto& block : flat->always_blocks) {
    walk(&block.statements, find);
  }
  if (order.empty()) {
    return;
  }
  auto set = [](const std::string& name, std::unique_ptr<Expr> value) {
    Statement stmt;
    stmt.kind = StatementKind::kAssign;
    stmt.assign.lhs = name;
    stmt.assign.rhs = std::move(value);
    stmt.assign.nonblocking = false;
    return stmt;
  };
  AlwaysBlock start;
  start.edge = EdgeKind::kInitial;
  start.is_decl_init = true;
  for (const auto& name : order) {
    const auto& names = forced[name];
    Net free = *FindNet(*flat, name);
    free.name = name + "__gpga_free";
    Net on;
    on.name = names.first;
    on.type = NetType::kReg;
    Net value = free;
    value.name = names.second;
    value.type = NetType::kReg;
    value.delay = DriveDelay{};
    for (auto& assign : flat->assigns) {
      if (assign.lhs == name) {
        assign.lhs = free.name;
      }
    }
    Assign show;
    show.lhs = name;
    show.is_implicit = true;
    show.rhs = MakeTernaryExpr(MakeIdentifierExpr(on.name),
                               MakeIdentifierExpr(value.name),
                               MakeIdentifierExpr(free.name));
    flat->assigns.push_back(std::move(show));
    for (auto& net : flat->nets) {
      if (net.name == name) {
        net.type = NetType::kWire;
        net.delay = DriveDelay{};
      }
    }
    start.statements.push_back(set(on.name, MakeNumberExprWidth(0u, 1)));
    flat->nets.push_back(std::move(free));
    flat->nets.push_back(std::move(on));
    flat->nets.push_back(std::move(value));
  }
  auto change = [&](Statement* stmt) {
    const bool force = stmt->kind == StatementKind::kForce;
    if ((!force && stmt->kind != StatementKind::kRelease) ||
        stmt->is_procedural) {
      return;
    }
    auto it = forced.find(force ? stmt->force_target : stmt->release_target);
    if (it == forced.end()) {
      return;
    }
    Statement both;
    both.kind = StatementKind::kBlock;
    if (force) {
      both.block.push_back(
          set(it->second.second, std::move(stmt->assign.rhs)));
    }
    both.block.push_back(
        set(it->second.first, MakeNumberExprWidth(force ? 1u : 0u, 1)));
    *stmt = std::move(both);
  };
  // The wire itself follows a moment later; a process that asks for it right
  // after "force" gets the new value.
  std::function<void(std::unique_ptr<Expr>*)> at_once =
      [&](std::unique_ptr<Expr>* slot) {
        Expr* expr = slot->get();
        if (!expr) {
          return;
        }
        const Expr* name = expr;
        if ((expr->kind == ExprKind::kSelect ||
             expr->kind == ExprKind::kIndex) &&
            expr->base) {
          name = expr->base.get();
        }
        for (auto* part : {&expr->operand, &expr->lhs, &expr->rhs,
                           &expr->condition, &expr->then_expr,
                           &expr->else_expr, &expr->index, &expr->lsb_expr,
                           &expr->msb_expr}) {
          at_once(part);
        }
        for (auto& element : expr->elements) {
          at_once(&element);
        }
        for (auto& arg : expr->call_args) {
          at_once(&arg);
        }
        if (name->kind != ExprKind::kIdentifier) {
          return;
        }
        auto it = forced.find(name->ident);
        if (it == forced.end()) {
          return;
        }
        const std::string wire = name->ident;
        auto with = [&](const std::string& other) {
          auto copy = gpga::CloneExpr(*expr);
          (name == expr ? copy : copy->base)->ident = other;
          return copy;
        };
        *slot = MakeTernaryExpr(MakeIdentifierExpr(it->second.first),
                                with(it->second.second),
                                with(wire + "__gpga_free"));
      };
  auto read = [&](Statement* stmt) {
    for (auto* slot : {&stmt->assign.rhs, &stmt->assign.lhs_index,
                       &stmt->assign.lhs_lsb_expr, &stmt->condition,
                       &stmt->while_condition, &stmt->repeat_count,
                       &stmt->case_expr}) {
      at_once(slot);
    }
    if (stmt->kind == StatementKind::kTaskCall &&
        stmt->task_name.rfind("$monitor", 0) != 0 &&
        stmt->task_name.rfind("$strobe", 0) != 0 &&
        stmt->task_name.rfind("$dump", 0) != 0) {
      for (auto& arg : stmt->task_args) {
        at_once(&arg);
      }
    }
  };
  for (auto& block : flat->always_blocks) {
    walk(&block.statements, change);
    if (block.edge == EdgeKind::kInitial) {
      walk(&block.statements, read);
    }
  }
  flat->always_blocks.insert(flat->always_blocks.begin(), std::move(start));
}

/// A wire with a driver for all of it and one for a part, or with parts that
/// overlap: every driver gets the whole wire, with z where it has no say.
void WidenPartialDrivers(Module* flat) {
  std::unordered_map<std::string, std::vector<size_t>> drivers;
  for (size_t i = 0; i < flat->assigns.size(); ++i) {
    drivers[flat->assigns[i].lhs].push_back(i);
  }
  for (const auto& net : flat->nets) {
    auto it = drivers.find(net.name);
    if (it == drivers.end() || it->second.size() < 2 || net.is_real ||
        net.type == NetType::kReg || net.array_size > 0) {
      continue;
    }
    std::vector<bool> taken(static_cast<size_t>(std::max(net.width, 1)));
    bool partial = false;
    bool clash = false;
    for (const size_t i : it->second) {
      const Assign& assign = flat->assigns[i];
      partial = partial || assign.lhs_has_range;
      const int low = assign.lhs_has_range
                          ? std::min(assign.lhs_msb, assign.lhs_lsb)
                          : 0;
      const int high = assign.lhs_has_range
                           ? std::max(assign.lhs_msb, assign.lhs_lsb)
                           : net.width - 1;
      for (int bit = std::max(low, 0); bit <= high && bit < net.width; ++bit) {
        clash = clash || taken[static_cast<size_t>(bit)];
        taken[static_cast<size_t>(bit)] = true;
      }
    }
    if (!partial || !clash) {
      continue;
    }
    for (const size_t i : it->second) {
      Assign& assign = flat->assigns[i];
      if (!assign.lhs_has_range) {
        continue;
      }
      const int low = std::min(assign.lhs_msb, assign.lhs_lsb);
      const int high = std::max(assign.lhs_msb, assign.lhs_lsb);
      if (low < 0 || high >= net.width) {
        continue;
      }
      auto whole = std::make_unique<Expr>();
      whole->kind = ExprKind::kConcat;
      if (high + 1 < net.width) {
        whole->elements.push_back(MakeFloating(net.width - high - 1));
      }
      whole->elements.push_back(
          MakeCastExpr(std::move(assign.rhs), high - low + 1, false));
      if (low > 0) {
        whole->elements.push_back(MakeFloating(low));
      }
      assign.rhs = std::move(whole);
      assign.lhs_has_range = false;
      assign.lhs_msb = 0;
      assign.lhs_lsb = 0;
    }
  }
}

/// Bits of a wire that no assignment reaches are z, not 0.
void FloatUndrivenBits(Module* flat) {
  std::unordered_map<std::string, std::vector<bool>> reached;
  std::unordered_set<std::string> whole;
  for (const auto& sw : flat->switches) {
    whole.insert(sw.a);
    whole.insert(sw.b);
  }
  for (const auto& block : flat->always_blocks) {
    for (const auto& stmt : block.statements) {
      CollectAssignedSignals(stmt, &whole);
    }
  }
  for (const auto& assign : flat->assigns) {
    if (!assign.lhs_has_range) {
      whole.insert(assign.lhs);
      continue;
    }
    std::vector<bool>& bits = reached[assign.lhs];
    const int low = std::min(assign.lhs_msb, assign.lhs_lsb);
    const int high = std::max(assign.lhs_msb, assign.lhs_lsb);
    if (low < 0) {
      whole.insert(assign.lhs);
      continue;
    }
    if (bits.size() <= static_cast<size_t>(high)) {
      bits.resize(static_cast<size_t>(high) + 1u, false);
    }
    std::fill(bits.begin() + low, bits.begin() + high + 1, true);
  }
  for (const auto& net : flat->nets) {
    auto it = reached.find(net.name);
    if (it == reached.end() || whole.count(net.name) > 0 ||
        net.array_size > 0 || net.is_real ||
        net.type != NetType::kWire) {
      continue;
    }
    std::vector<bool>& bits = it->second;
    bits.resize(static_cast<size_t>(std::max(net.width, 1)), false);
    for (size_t low = 0; low < bits.size();) {
      if (bits[low]) {
        ++low;
        continue;
      }
      size_t high = low;
      while (high + 1u < bits.size() && !bits[high + 1u]) {
        ++high;
      }
      auto bit = std::make_unique<Expr>();
      bit->kind = ExprKind::kNumber;
      bit->z_bits = 1;
      bit->number_width = 1;
      bit->has_width = true;
      bit->has_base = true;
      bit->base_char = 'b';
      bit->is_signed = true;
      auto all = std::make_unique<Expr>();
      all->kind = ExprKind::kUnary;
      all->unary_op = 'S';
      all->operand = std::move(bit);
      Assign assign;
      assign.lhs = net.name;
      assign.lhs_has_range = true;
      assign.lhs_msb = static_cast<int>(high);
      assign.lhs_lsb = static_cast<int>(low);
      assign.rhs = std::move(all);
      flat->assigns.push_back(std::move(assign));
      low = high + 1u;
    }
  }
}

void WarnUndrivenWires(const Module& flat, Diagnostics* diagnostics,
                       bool enable_4state) {
  std::unordered_set<std::string> driven;
  for (const auto& assign : flat.assigns) {
    driven.insert(assign.lhs);
  }
  for (const auto& block : flat.always_blocks) {
    for (const auto& stmt : block.statements) {
      CollectAssignedSignals(stmt, &driven);
    }
  }
  for (const auto& net : flat.nets) {
    if (net.type == NetType::kReg || net.array_size > 0) {
      continue;
    }
    if (net.type == NetType::kTri0 || net.type == NetType::kTri1 ||
        net.type == NetType::kSupply0 || net.type == NetType::kSupply1) {
      continue;
    }
    if (driven.count(net.name) > 0) {
      continue;
    }
    diagnostics->Add(Severity::kWarning,
                     "undriven wire '" + net.name + "' defaults to " +
                         std::string(enable_4state ? "Z" : "0") +
                         " in v0");
  }
}

bool IsDeclaredSignal(const Module& module, const std::string& name) {
  for (const auto& port : module.ports) {
    if (port.name == name) {
      return true;
    }
  }
  for (const auto& net : module.nets) {
    if (net.name == name) {
      return true;
    }
  }
  return false;
}

bool IsDeclaredEvent(const Module& module, const std::string& name) {
  for (const auto& event_decl : module.events) {
    if (event_decl.name == name) {
      return true;
    }
  }
  return false;
}

bool IsDeclaredLocal(const std::unordered_set<std::string>* locals,
                     const std::string& name) {
  return locals && locals->count(name) > 0;
}

bool IsDeclaredSignalOrEventOrLocal(
    const Module& module, const std::string& name,
    const std::unordered_set<std::string>* locals) {
  if (IsDeclaredLocal(locals, name)) {
    return true;
  }
  return IsDeclaredSignal(module, name) || IsDeclaredEvent(module, name);
}

bool IsSystemTaskName(const std::string& name) {
  return !name.empty() && name[0] == '$';
}

bool SystemTaskAllowsScope(const std::string& name) {
  return name == "$dumpvars" || name == "$dumpports" ||
         name == "$printtimescale";
}

bool IsModuleOrInstanceName(const Module& module, const std::string& name) {
  if (module.name == name) {
    return true;
  }
  for (const auto& inst : module.instances) {
    if (inst.name == name) {
      return true;
    }
  }
  return false;
}

bool ValidateExprIdentifiers(const Expr* expr, const Module& module,
                             Diagnostics* diagnostics,
                             const std::unordered_set<std::string>* locals) {
  if (!expr) {
    return true;
  }
  bool ok = true;
  switch (expr->kind) {
    case ExprKind::kIdentifier:
      if (expr->ident.find('.') != std::string::npos ||
          expr->ident.find("__") != std::string::npos) {
        break;
      }
      if (!IsDeclaredSignalOrEventOrLocal(module, expr->ident, locals)) {
        diagnostics->Add(Severity::kError,
                         "unknown signal '" + expr->ident + "'");
        ok = false;
      }
      break;
    case ExprKind::kNumber:
    case ExprKind::kString:
      break;
    case ExprKind::kUnary:
      ok &= ValidateExprIdentifiers(expr->operand.get(), module, diagnostics,
                                    locals);
      break;
    case ExprKind::kBinary:
      ok &= ValidateExprIdentifiers(expr->lhs.get(), module, diagnostics,
                                    locals);
      ok &= ValidateExprIdentifiers(expr->rhs.get(), module, diagnostics,
                                    locals);
      break;
    case ExprKind::kTernary:
      ok &= ValidateExprIdentifiers(expr->condition.get(), module, diagnostics,
                                    locals);
      ok &= ValidateExprIdentifiers(expr->then_expr.get(), module, diagnostics,
                                    locals);
      ok &= ValidateExprIdentifiers(expr->else_expr.get(), module, diagnostics,
                                    locals);
      break;
    case ExprKind::kSelect:
      ok &= ValidateExprIdentifiers(expr->base.get(), module, diagnostics,
                                    locals);
      ok &= ValidateExprIdentifiers(expr->msb_expr.get(), module, diagnostics,
                                    locals);
      ok &= ValidateExprIdentifiers(expr->lsb_expr.get(), module, diagnostics,
                                    locals);
      break;
    case ExprKind::kIndex:
      ok &= ValidateExprIdentifiers(expr->base.get(), module, diagnostics,
                                    locals);
      ok &= ValidateExprIdentifiers(expr->index.get(), module, diagnostics,
                                    locals);
      break;
    case ExprKind::kCall:
      for (const auto& arg : expr->call_args) {
        ok &= ValidateExprIdentifiers(arg.get(), module, diagnostics, locals);
      }
      break;
    case ExprKind::kConcat:
      ok &= ValidateExprIdentifiers(expr->repeat_expr.get(), module,
                                    diagnostics, locals);
      for (const auto& element : expr->elements) {
        ok &= ValidateExprIdentifiers(element.get(), module, diagnostics,
                                      locals);
      }
      break;
  }
  return ok;
}

bool ValidateAssignTarget(const Module& module, const std::string& name,
                          Diagnostics* diagnostics,
                          const std::unordered_set<std::string>* locals) {
  if (IsDeclaredLocal(locals, name)) {
    return true;
  }
  if (name.find('.') != std::string::npos ||
      name.find("__") != std::string::npos) {
    return true;
  }
  if (!IsDeclaredSignal(module, name)) {
    diagnostics->Add(Severity::kError,
                     "assignment target '" + name + "' is not declared");
    return false;
  }
  return true;
}

bool ValidateStatementIdentifiers(const Statement& stmt, const Module& module,
                                  Diagnostics* diagnostics,
                                  const std::unordered_set<std::string>* locals) {
  bool ok = true;
  switch (stmt.kind) {
    case StatementKind::kAssign:
    case StatementKind::kForce:
    case StatementKind::kRelease:
      ok &=
          ValidateAssignTarget(module, stmt.assign.lhs, diagnostics, locals);
      for (const auto& index_expr : stmt.assign.lhs_indices) {
        ok &= ValidateExprIdentifiers(index_expr.get(), module, diagnostics,
                                      locals);
      }
      ok &= ValidateExprIdentifiers(stmt.assign.lhs_index.get(), module,
                                    diagnostics, locals);
      ok &= ValidateExprIdentifiers(stmt.assign.lhs_msb_expr.get(), module,
                                    diagnostics, locals);
      ok &= ValidateExprIdentifiers(stmt.assign.lhs_lsb_expr.get(), module,
                                    diagnostics, locals);
      ok &= ValidateExprIdentifiers(stmt.assign.rhs.get(), module, diagnostics,
                                    locals);
      ok &= ValidateExprIdentifiers(stmt.assign.delay.get(), module,
                                    diagnostics, locals);
      break;
    case StatementKind::kIf:
      ok &=
          ValidateExprIdentifiers(stmt.condition.get(), module, diagnostics,
                                  locals);
      for (const auto& inner : stmt.then_branch) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      for (const auto& inner : stmt.else_branch) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kBlock:
      for (const auto& inner : stmt.block) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kCase:
      ok &=
          ValidateExprIdentifiers(stmt.case_expr.get(), module, diagnostics,
                                  locals);
      for (const auto& item : stmt.case_items) {
        for (const auto& label : item.labels) {
          ok &= ValidateExprIdentifiers(label.get(), module, diagnostics,
                                        locals);
        }
        for (const auto& inner : item.body) {
          ok &= ValidateStatementIdentifiers(inner, module, diagnostics,
                                             locals);
        }
      }
      for (const auto& inner : stmt.default_branch) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kFor:
      if (!stmt.for_init_lhs.empty()) {
        ok &= ValidateAssignTarget(module, stmt.for_init_lhs, diagnostics,
                                   locals);
      }
      ok &= ValidateExprIdentifiers(stmt.for_init_rhs.get(), module,
                                    diagnostics, locals);
      ok &= ValidateExprIdentifiers(stmt.for_condition.get(), module,
                                    diagnostics, locals);
      if (!stmt.for_step_lhs.empty()) {
        ok &= ValidateAssignTarget(module, stmt.for_step_lhs, diagnostics,
                                   locals);
      }
      ok &= ValidateExprIdentifiers(stmt.for_step_rhs.get(), module,
                                    diagnostics, locals);
      for (const auto& inner : stmt.for_body) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kWhile:
      ok &= ValidateExprIdentifiers(stmt.while_condition.get(), module,
                                    diagnostics, locals);
      for (const auto& inner : stmt.while_body) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kRepeat:
      ok &= ValidateExprIdentifiers(stmt.repeat_count.get(), module,
                                    diagnostics, locals);
      for (const auto& inner : stmt.repeat_body) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kDelay:
      ok &=
          ValidateExprIdentifiers(stmt.delay.get(), module, diagnostics, locals);
      for (const auto& inner : stmt.delay_body) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kEventControl:
      ok &= ValidateExprIdentifiers(stmt.event_expr.get(), module, diagnostics,
                                    locals);
      for (const auto& item : stmt.event_items) {
        ok &= ValidateExprIdentifiers(item.expr.get(), module, diagnostics,
                                      locals);
      }
      for (const auto& inner : stmt.event_body) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kEventTrigger:
      if (!IsDeclaredEvent(module, stmt.trigger_target)) {
        diagnostics->Add(
            Severity::kError,
            "event '" + stmt.trigger_target + "' is not declared");
        ok = false;
      }
      break;
    case StatementKind::kWait:
      ok &= ValidateExprIdentifiers(stmt.wait_condition.get(), module,
                                    diagnostics, locals);
      for (const auto& inner : stmt.wait_body) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kForever:
      for (const auto& inner : stmt.forever_body) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kFork:
      for (const auto& inner : stmt.fork_branches) {
        ok &= ValidateStatementIdentifiers(inner, module, diagnostics, locals);
      }
      break;
    case StatementKind::kDisable:
      break;
    case StatementKind::kTaskCall:
      if (IsSystemTaskName(stmt.task_name) &&
          SystemTaskAllowsScope(stmt.task_name)) {
        for (const auto& arg : stmt.task_args) {
          if (!arg) {
            continue;
          }
          if (arg->kind == ExprKind::kIdentifier &&
              !IsDeclaredSignalOrEventOrLocal(module, arg->ident, locals)) {
            if (arg->ident.find('.') != std::string::npos ||
                arg->ident.find("__") != std::string::npos) {
              continue;
            }
            if (!IsModuleOrInstanceName(module, arg->ident)) {
              continue;
            }
            continue;
          }
          ok &= ValidateExprIdentifiers(arg.get(), module, diagnostics, locals);
        }
      } else {
        for (const auto& arg : stmt.task_args) {
          ok &= ValidateExprIdentifiers(arg.get(), module, diagnostics, locals);
        }
      }
      break;
  }
  return ok;
}

bool ValidateModuleIdentifiers(const Module& module,
                               Diagnostics* diagnostics) {
  bool ok = true;
  for (const auto& assign : module.assigns) {
    ok &= ValidateAssignTarget(module, assign.lhs, diagnostics, nullptr);
    ok &= ValidateExprIdentifiers(assign.rhs.get(), module, diagnostics,
                                  nullptr);
  }
  for (const auto& sw : module.switches) {
    ok &= ValidateAssignTarget(module, sw.a, diagnostics, nullptr);
    ok &= ValidateAssignTarget(module, sw.b, diagnostics, nullptr);
    ok &= ValidateExprIdentifiers(sw.control.get(), module, diagnostics,
                                  nullptr);
    ok &= ValidateExprIdentifiers(sw.control_n.get(), module, diagnostics,
                                  nullptr);
  }
  for (const auto& block : module.always_blocks) {
    for (const auto& stmt : block.statements) {
      ok &= ValidateStatementIdentifiers(stmt, module, diagnostics, nullptr);
    }
  }
  for (const auto& task : module.tasks) {
    std::unordered_set<std::string> locals;
    for (const auto& arg : task.args) {
      locals.insert(arg.name);
    }
    for (const auto& stmt : task.body) {
      ok &= ValidateStatementIdentifiers(stmt, module, diagnostics, &locals);
    }
  }
  return ok;
}

void WarnUndeclaredClocks(const Module& flat, Diagnostics* diagnostics) {
  for (const auto& block : flat.always_blocks) {
    if (block.edge == EdgeKind::kCombinational ||
        block.edge == EdgeKind::kInitial) {
      continue;
    }
    if (!IsDeclaredSignal(flat, block.clock)) {
      diagnostics->Add(Severity::kWarning,
                       "clock '" + block.clock +
                           "' in always block is not declared");
    }
  }
}

bool HasNonblockingAssign(const Statement& stmt) {
  if (stmt.kind == StatementKind::kAssign) {
    return stmt.assign.nonblocking;
  }
  if (stmt.kind == StatementKind::kIf) {
    for (const auto& inner : stmt.then_branch) {
      if (HasNonblockingAssign(inner)) {
        return true;
      }
    }
    for (const auto& inner : stmt.else_branch) {
      if (HasNonblockingAssign(inner)) {
        return true;
      }
    }
    return false;
  }
  if (stmt.kind == StatementKind::kBlock) {
    for (const auto& inner : stmt.block) {
      if (HasNonblockingAssign(inner)) {
        return true;
      }
    }
  }
  if (stmt.kind == StatementKind::kCase) {
    for (const auto& item : stmt.case_items) {
      for (const auto& inner : item.body) {
        if (HasNonblockingAssign(inner)) {
          return true;
        }
      }
    }
    for (const auto& inner : stmt.default_branch) {
      if (HasNonblockingAssign(inner)) {
        return true;
      }
    }
  }
  if (stmt.kind == StatementKind::kFor) {
    for (const auto& inner : stmt.for_body) {
      if (HasNonblockingAssign(inner)) {
        return true;
      }
    }
  }
  if (stmt.kind == StatementKind::kWhile) {
    for (const auto& inner : stmt.while_body) {
      if (HasNonblockingAssign(inner)) {
        return true;
      }
    }
  }
  if (stmt.kind == StatementKind::kRepeat) {
    for (const auto& inner : stmt.repeat_body) {
      if (HasNonblockingAssign(inner)) {
        return true;
      }
    }
  }
  return false;
}

void WarnNonblockingInCombAlways(const Module& flat,
                                 Diagnostics* diagnostics) {
  for (const auto& block : flat.always_blocks) {
    if (block.edge != EdgeKind::kCombinational) {
      continue;
    }
    for (const auto& stmt : block.statements) {
      if (HasNonblockingAssign(stmt)) {
        diagnostics->Add(
            Severity::kWarning,
            "nonblocking assignment in always @* (prefer blocking '=')");
        break;
      }
    }
  }
}

bool InlineModule(const Program& program, const Module& module,
                  const std::string& prefix, const std::string& hier_prefix,
                  const ParamBindings& params,
                  const std::unordered_map<std::string, PortBinding>& port_map,
                  Module* out, Diagnostics* diagnostics,
                  std::unordered_set<std::string>* stack,
                  std::unordered_set<std::string>* net_names,
                  std::unordered_map<std::string, std::string>* flat_to_hier,
                  bool enable_4state,
                  const std::vector<DefParam>* inherited_defparams) {
  if (stack->count(module.name) > 0) {
    diagnostics->Add(Severity::kError,
                     "recursive module instantiation detected");
    return false;
  }
  if (!module.faults.empty()) {
    for (const auto& fault : module.faults) {
      diagnostics->Add(Severity::kError, fault);
    }
    return false;
  }
  stack->insert(module.name);
  const int origin_depth =
      static_cast<int>(std::count(hier_prefix.begin(), hier_prefix.end(), '.'));

  std::unordered_set<std::string> port_names;
  std::unordered_set<std::string> local_net_names;
  std::unordered_set<std::string> local_event_names;
  for (const auto& port : module.ports) {
    port_names.insert(port.name);
  }
  for (const auto& net : module.nets) {
    local_net_names.insert(net.name);
  }
  for (const auto& event_decl : module.events) {
    local_event_names.insert(event_decl.name);
  }
  std::unordered_set<std::string> labels;
  std::function<void(const std::vector<Statement>&)> find_labels =
      [&](const std::vector<Statement>& statements) {
        for (const auto& stmt : statements) {
          if (!stmt.block_label.empty()) {
            labels.insert(stmt.block_label);
          }
          for (const auto* body :
               {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
                &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
                &stmt.forever_body, &stmt.fork_branches, &stmt.then_branch,
                &stmt.else_branch, &stmt.block, &stmt.default_branch}) {
            find_labels(*body);
          }
          for (const auto& item : stmt.case_items) {
            find_labels(item.body);
          }
        }
      };
  for (const auto& block : module.always_blocks) {
    find_labels(block.statements);
  }
  std::unordered_set<std::string> instance_names;
  for (const auto& instance : module.instances) {
    instance_names.insert(instance.name);
  }
  if (!ValidateDefparamsForModule(program, module.defparams, instance_names,
                                  module.generate_labels, diagnostics)) {
    return false;
  }
  if (inherited_defparams &&
      !ValidateDefparamsForModule(program, *inherited_defparams,
                                  instance_names, module.generate_labels,
                                  diagnostics)) {
    return false;
  }

  auto rename = [&](const std::string& ident) -> std::string {
    if (ident.find('.') != std::string::npos) {
      std::string top_name = hier_prefix;
      size_t top_dot = top_name.find('.');
      if (top_dot != std::string::npos) {
        top_name = top_name.substr(0, top_dot);
      }
      bool absolute = (!top_name.empty() &&
                       ident.rfind(top_name + ".", 0) == 0);
      std::string path = ident;
      if (absolute) {
        path = ident.substr(top_name.size() + 1);
      }
      std::string flat;
      size_t start = 0;
      while (start < path.size()) {
        size_t next = path.find('.', start);
        if (next == std::string::npos) {
          flat += path.substr(start);
          break;
        }
        flat += path.substr(start, next - start);
        flat += "__";
        start = next + 1;
      }
      if (!absolute && !prefix.empty()) {
        flat = prefix + flat;
      }
      return flat;
    }
    if (ident == kRandomSeed || ident == kUrandomSeed) {
      return ident;  // one for the whole design
    }
    auto it = port_map.find(ident);
    if (it != port_map.end()) {
      return it->second.signal;
    }
    if (!prefix.empty() &&
        (port_names.count(ident) > 0 || labels.count(ident) > 0 || local_net_names.count(ident) > 0 ||
         local_event_names.count(ident) > 0)) {
      return prefix + ident;
    }
    return ident;
  };
  auto clone_delay = [&](const DriveDelay& delay, DriveDelay* cloned) -> bool {
    for (auto part : {&DriveDelay::rise, &DriveDelay::fall, &DriveDelay::off}) {
      if (delay.*part) {
        cloned->*part = CloneExprWithParams(*(delay.*part), rename, params,
                                            &module, diagnostics, nullptr);
        if (!(cloned->*part)) {
          return false;
        }
        cloned->*part = DelayInTicks(
            SimplifyExpr(gpga::CloneExpr(*(cloned->*part)), *out), module, *out);
      }
    }
    return true;
  };

  auto lookup_type = [&](const std::string& ident) -> NetType {
    for (const auto& net : module.nets) {
      if (net.name == ident) {
        return net.type;
      }
    }
    return NetType::kWire;
  };
  auto lookup_real = [&](const std::string& ident) -> bool {
    for (const auto& net : module.nets) {
      if (net.name == ident) {
        return net.is_real;
      }
    }
    return false;
  };
  auto lookup_charge = [&](const std::string& ident) -> ChargeStrength {
    for (const auto& net : module.nets) {
      if (net.name == ident) {
        return net.charge;
      }
    }
    return ChargeStrength::kNone;
  };

  auto register_event = [&](const std::string& name,
                            const std::string& hier_path) -> bool {
    auto it = flat_to_hier->find(name);
    if (it != flat_to_hier->end() && it->second != hier_path) {
      diagnostics->Add(Severity::kError,
                       "flattened event name collision for '" + name + "'");
      return false;
    }
    (*flat_to_hier)[name] = hier_path;
    return true;
  };

  std::unordered_map<std::string, std::string> task_renames;
  for (const auto& task : module.tasks) {
    task_renames[task.name] =
        prefix.empty() ? task.name : (prefix + task.name);
  }
  const auto* prev_task_renames = g_task_renames;
  g_task_renames = &task_renames;
  const std::string prev_scope_path = g_scope_path;
  g_scope_path = hier_prefix;

  if (prefix.empty()) {
    out->name = module.name;
    out->unconnected_drive = module.unconnected_drive;
    out->parameters.clear();
    for (const auto& param : module.parameters) {
      Parameter flat_param;
      flat_param.name = param.name;
      flat_param.is_local = param.is_local;
      flat_param.is_real = param.is_real;
      flat_param.is_signed = param.is_signed;
      flat_param.has_sign = param.has_sign;
      flat_param.width = param.width;
      flat_param.msb_expr = param.msb_expr;
      flat_param.lsb_expr = param.lsb_expr;
      auto it = params.exprs.find(param.name);
      if (it != params.exprs.end()) {
        flat_param.value = gpga::CloneExpr(*it->second);
      } else if (param.value) {
        flat_param.value = CloneExprWithParams(
            *param.value, [](const std::string& ident) { return ident; },
            params, &module, diagnostics, nullptr);
        if (!flat_param.value) {
          return false;
        }
      }
      out->parameters.push_back(std::move(flat_param));
    }
    out->ports.clear();
    for (const auto& port : module.ports) {
      int width = port.width;
      if (!ResolveRangeWidth(port.width, port.msb_expr, port.lsb_expr, params,
                             module, &width, diagnostics,
                             "port '" + port.name + "'")) {
        return false;
      }
      Port flat_port;
      flat_port.dir = port.dir;
      flat_port.name = port.name;
      flat_port.width = width;
      flat_port.is_signed = port.is_signed;
      flat_port.is_real = port.is_real;
      out->ports.push_back(std::move(flat_port));
      (*flat_to_hier)[port.name] = hier_prefix + "." + port.name;
    }
    for (const auto& net : module.nets) {
      if (net.name == kRandomSeed || net.name == kUrandomSeed) {
        if (net_names->insert(net.name).second) {
          out->nets.push_back(net);
        }
        continue;
      }
      int width = net.width;
      if (!ResolveRangeWidth(net.width, net.msb_expr, net.lsb_expr, params,
                             module, &width, diagnostics,
                             "net '" + net.name + "'")) {
        return false;
      }
      std::vector<int> array_dims;
      if (!ResolveArrayDims(net, params, module, &array_dims, diagnostics,
                            "net '" + net.name + "' array range")) {
        return false;
      }
      if (!AddFlatNet(net.name, width, net.is_signed, net.type, net.charge,
                      array_dims, net.is_real, hier_prefix + "." + net.name,
                      out, net_names, flat_to_hier, diagnostics)) {
        return false;
      }
      if (net.delay && !clone_delay(net.delay, &out->nets.back().delay)) {
        return false;
      }
    }
    out->events.clear();
    for (const auto& event_decl : module.events) {
      out->events.push_back(event_decl);
      if (!register_event(event_decl.name,
                          hier_prefix + "." + event_decl.name)) {
        return false;
      }
    }
    out->tasks.clear();
    for (const auto& task : module.tasks) {
      Task flat_task;
      flat_task.name = task_renames[task.name];
      for (const auto& arg : task.args) {
        int width = arg.width;
        if (!ResolveRangeWidth(arg.width, arg.msb_expr, arg.lsb_expr, params,
                               module, &width, diagnostics,
                               "task '" + task.name + "' arg '" + arg.name +
                                   "'")) {
          return false;
        }
        TaskArg flat_arg;
        flat_arg.dir = arg.dir;
        flat_arg.name = arg.name;
        flat_arg.width = width;
        flat_arg.is_signed = arg.is_signed;
        flat_arg.is_real = arg.is_real;
        flat_task.args.push_back(std::move(flat_arg));
      }
      if (!CloneStatementList(task.body, rename, params, module, *out,
                              &flat_task.body, diagnostics)) {
        return false;
      }
      out->tasks.push_back(std::move(flat_task));
    }
  } else {
    for (const auto& port : module.ports) {
      if (port_map.find(port.name) != port_map.end()) {
        continue;
      }
      int width = port.width;
      if (!ResolveRangeWidth(port.width, port.msb_expr, port.lsb_expr, params,
                             module, &width, diagnostics,
                             "port '" + port.name + "'")) {
        return false;
      }
      NetType type = lookup_type(port.name);
      if (!AddFlatNet(prefix + port.name, width, port.is_signed, type,
                      lookup_charge(port.name), {}, lookup_real(port.name),
                      hier_prefix + "." + port.name, out, net_names,
                      flat_to_hier, diagnostics)) {
        return false;
      }
    }
    for (const auto& net : module.nets) {
      if (net.name == kRandomSeed || net.name == kUrandomSeed) {
        if (net_names->insert(net.name).second) {
          out->nets.push_back(net);
        }
        continue;
      }
      int width = net.width;
      if (!ResolveRangeWidth(net.width, net.msb_expr, net.lsb_expr, params,
                             module, &width, diagnostics,
                             "net '" + net.name + "'")) {
        return false;
      }
      std::vector<int> array_dims;
      if (!ResolveArrayDims(net, params, module, &array_dims, diagnostics,
                            "net '" + net.name + "' array range")) {
        return false;
      }
      if (!AddFlatNet(prefix + net.name, width, net.is_signed, net.type,
                      net.charge, array_dims, net.is_real,
                      hier_prefix + "." + net.name, out, net_names,
                      flat_to_hier, diagnostics)) {
        return false;
      }
      if (net.delay && !clone_delay(net.delay, &out->nets.back().delay)) {
        return false;
      }
    }
    for (const auto& event_decl : module.events) {
      EventDecl flat_event;
      flat_event.name = prefix + event_decl.name;
      out->events.push_back(std::move(flat_event));
      if (!register_event(prefix + event_decl.name,
                          hier_prefix + "." + event_decl.name)) {
        return false;
      }
    }
    for (const auto& task : module.tasks) {
      Task flat_task;
      flat_task.name = task_renames[task.name];
      for (const auto& arg : task.args) {
        int width = arg.width;
        if (!ResolveRangeWidth(arg.width, arg.msb_expr, arg.lsb_expr, params,
                               module, &width, diagnostics,
                               "task '" + task.name + "' arg '" + arg.name +
                                   "'")) {
          return false;
        }
        TaskArg flat_arg;
        flat_arg.dir = arg.dir;
        flat_arg.name = arg.name;
        flat_arg.width = width;
        flat_arg.is_signed = arg.is_signed;
        flat_arg.is_real = arg.is_real;
        flat_task.args.push_back(std::move(flat_arg));
      }
      if (!CloneStatementList(task.body, rename, params, module, *out,
                              &flat_task.body, diagnostics)) {
        return false;
      }
      out->tasks.push_back(std::move(flat_task));
    }
  }

  for (const auto& assign : module.assigns) {
    Assign flattened;
    flattened.lhs = rename(assign.lhs);
    flattened.lhs_has_range = assign.lhs_has_range;
    flattened.lhs_msb = assign.lhs_msb;
    flattened.lhs_lsb = assign.lhs_lsb;
    auto number_of = [&](const std::shared_ptr<Expr>& expr, int64_t* value) {
      return EvalConstExprValueWithFunctions(
          *expr, params, module, value, diagnostics,
          "the select of '" + assign.lhs + "'");
    };
    if (assign.lhs_msb_expr && assign.lhs_lsb_expr) {
      int64_t msb = 0;
      int64_t lsb = 0;
      if (!number_of(assign.lhs_msb_expr, &msb) ||
          !number_of(assign.lhs_lsb_expr, &lsb)) {
        return false;
      }
      flattened.lhs_msb = static_cast<int>(std::max(msb, lsb));
      flattened.lhs_lsb = static_cast<int>(std::min(msb, lsb));
    }
    for (const auto& element : assign.lhs_elements) {
      int64_t value = 0;
      if (!number_of(element, &value)) {
        return false;
      }
      flattened.lhs_elements.push_back(
          MakeNumberExprSignedWidth(value, 32));
    }
    flattened.strength0 = assign.strength0;
    flattened.strength1 = assign.strength1;
    flattened.has_strength = assign.has_strength;
    flattened.is_implicit = assign.is_implicit;
    flattened.is_mos = assign.is_mos;
    flattened.is_resistive = assign.is_resistive;
    flattened.is_derived = assign.is_derived;
    flattened.origin_depth = origin_depth;
    if (!clone_delay(assign.delay, &flattened.delay)) {
      return false;
    }
    if (assign.rhs) {
      flattened.rhs =
          CloneExprWithParams(*assign.rhs, rename, params, &module,
                              diagnostics, nullptr);
      if (!flattened.rhs) {
        return false;
      }
      flattened.rhs = SimplifyExpr(std::move(flattened.rhs), *out);
    } else {
      flattened.rhs = nullptr;
    }
    out->assigns.push_back(std::move(flattened));
  }
  for (const auto& sw : module.switches) {
    Switch flattened;
    flattened.kind = sw.kind;
    flattened.a = rename(sw.a);
    flattened.b = rename(sw.b);
    for (int side = 0; side < 2; ++side) {
      const auto& bit = side == 0 ? sw.a_bit : sw.b_bit;
      if (bit) {
        int64_t value = 0;
        if (!EvalConstExprValueWithFunctions(*bit, params, module, &value,
                                             diagnostics,
                                             "the terminal of a switch")) {
          return false;
        }
        (side == 0 ? flattened.a_bit : flattened.b_bit) =
            MakeNumberExprSignedWidth(value, 32);
      }
    }
    flattened.strength0 = sw.strength0;
    flattened.strength1 = sw.strength1;
    flattened.has_strength = sw.has_strength;
    flattened.is_resistive = sw.is_resistive;
    if (sw.control) {
      flattened.control = CloneExprWithParams(*sw.control, rename, params,
                                              &module, diagnostics, nullptr);
      if (!flattened.control) {
        return false;
      }
      flattened.control = SimplifyExpr(std::move(flattened.control), *out);
    }
    if (sw.control_n) {
      flattened.control_n = CloneExprWithParams(*sw.control_n, rename, params,
                                                &module, diagnostics, nullptr);
      if (!flattened.control_n) {
        return false;
      }
      flattened.control_n = SimplifyExpr(std::move(flattened.control_n), *out);
    }
    out->switches.push_back(std::move(flattened));
  }
  for (const auto& block : module.always_blocks) {
    AlwaysBlock flattened;
    flattened.edge = block.edge;
    flattened.clock = rename(block.clock);
    flattened.sensitivity = block.sensitivity;
    flattened.is_synthesized = block.is_synthesized;
    flattened.is_decl_init = block.is_decl_init;
    flattened.origin_depth = origin_depth;
    if (!CloneStatementList(block.statements, rename, params, module, *out,
                            &flattened.statements, diagnostics)) {
      return false;
    }
    out->always_blocks.push_back(std::move(flattened));
  }

  auto clone_timing_expr = [&](const std::unique_ptr<Expr>& expr)
      -> std::unique_ptr<Expr> {
    if (!expr) {
      return nullptr;
    }
    auto cloned = CloneExprWithParams(*expr, rename, params, &module,
                                      diagnostics, nullptr);
    if (!cloned) {
      return nullptr;
    }
    return SimplifyExpr(std::move(cloned), *out);
  };
  auto clone_timing_event = [&](const TimingCheckEvent& event,
                                TimingCheckEvent* out_event) -> bool {
    if (!out_event) {
      return false;
    }
    out_event->edge = event.edge;
    out_event->has_edge_list = event.has_edge_list;
    out_event->edge_list = event.edge_list;
    out_event->raw_expr = event.raw_expr;
    out_event->raw_cond = event.raw_cond;
    out_event->expr = clone_timing_expr(event.expr);
    out_event->cond = clone_timing_expr(event.cond);
    if ((event.expr && !out_event->expr) || (event.cond && !out_event->cond)) {
      return false;
    }
    return true;
  };
  auto clone_assign_target = [&](const SequentialAssign& assign,
                                 SequentialAssign* out_assign) -> bool {
    if (!out_assign) {
      return false;
    }
    out_assign->lhs = rename(assign.lhs);
    out_assign->lhs_has_range = assign.lhs_has_range;
    out_assign->lhs_indexed_range = assign.lhs_indexed_range;
    out_assign->lhs_indexed_desc = assign.lhs_indexed_desc;
    out_assign->lhs_indexed_width = assign.lhs_indexed_width;
    out_assign->lhs_msb = assign.lhs_msb;
    out_assign->lhs_lsb = assign.lhs_lsb;
    out_assign->nonblocking = assign.nonblocking;
    out_assign->lhs_indices.clear();
    out_assign->lhs_indices.reserve(assign.lhs_indices.size());
    for (const auto& index : assign.lhs_indices) {
      if (!index) {
        continue;
      }
      auto cloned = clone_timing_expr(index);
      if (!cloned) {
        return false;
      }
      out_assign->lhs_indices.push_back(std::move(cloned));
    }
    if (assign.lhs_index) {
      out_assign->lhs_index = clone_timing_expr(assign.lhs_index);
      if (!out_assign->lhs_index) {
        return false;
      }
    }
    if (assign.lhs_msb_expr) {
      out_assign->lhs_msb_expr = clone_timing_expr(assign.lhs_msb_expr);
      if (!out_assign->lhs_msb_expr) {
        return false;
      }
    }
    if (assign.lhs_lsb_expr) {
      out_assign->lhs_lsb_expr = clone_timing_expr(assign.lhs_lsb_expr);
      if (!out_assign->lhs_lsb_expr) {
        return false;
      }
    }
    return true;
  };

  auto clone_limit = [&](const std::unique_ptr<Expr>& expr) {
    return DelayInTicks(clone_timing_expr(expr), module, *out);
  };
  for (const auto& check : module.timing_checks) {
    TimingCheck flattened;
    flattened.name = check.name;
    flattened.edge = check.edge;
    flattened.signal = check.signal;
    flattened.condition = check.condition;
    flattened.kind = check.kind;
    flattened.line = check.line;
    flattened.column = check.column;
    if (!clone_timing_event(check.data_event, &flattened.data_event)) {
      return false;
    }
    if (!clone_timing_event(check.ref_event, &flattened.ref_event)) {
      return false;
    }
    flattened.limit.min = clone_limit(check.limit.min);
    flattened.limit.typ = clone_limit(check.limit.typ);
    flattened.limit.max = clone_limit(check.limit.max);
    flattened.limit2.min = clone_limit(check.limit2.min);
    flattened.limit2.typ = clone_limit(check.limit2.typ);
    flattened.limit2.max = clone_limit(check.limit2.max);
    if ((check.limit.min && !flattened.limit.min) ||
        (check.limit.typ && !flattened.limit.typ) ||
        (check.limit.max && !flattened.limit.max) ||
        (check.limit2.min && !flattened.limit2.min) ||
        (check.limit2.typ && !flattened.limit2.typ) ||
        (check.limit2.max && !flattened.limit2.max)) {
      return false;
    }
    flattened.threshold = clone_timing_expr(check.threshold);
    flattened.check_cond = clone_timing_expr(check.check_cond);
    flattened.event_based_flag = clone_timing_expr(check.event_based_flag);
    flattened.remain_active_flag = clone_timing_expr(check.remain_active_flag);
    if ((check.threshold && !flattened.threshold) ||
        (check.check_cond && !flattened.check_cond) ||
        (check.event_based_flag && !flattened.event_based_flag) ||
        (check.remain_active_flag && !flattened.remain_active_flag)) {
      return false;
    }
    if (!check.notifier.empty()) {
      flattened.notifier = rename(check.notifier);
    }
    if (!check.delayed_ref.empty()) {
      flattened.delayed_ref = rename(check.delayed_ref);
    }
    if (!check.delayed_data.empty()) {
      flattened.delayed_data = rename(check.delayed_data);
    }
    out->timing_checks.push_back(std::move(flattened));
  }

  for (const auto& path : module.specify_paths) {
    SpecifyPath flattened;
    flattened.kind = path.kind;
    flattened.polarity = path.polarity;
    flattened.is_conditional = path.is_conditional;
    flattened.is_ifnone = path.is_ifnone;
    flattened.showcancelled = path.showcancelled;
    flattened.line = path.line;
    flattened.column = path.column;
    if (!clone_timing_event(path.input_event, &flattened.input_event)) {
      return false;
    }
    flattened.data_expr = clone_timing_expr(path.data_expr);
    if (path.data_expr && !flattened.data_expr) {
      return false;
    }
    flattened.condition = clone_timing_expr(path.condition);
    if (path.condition && !flattened.condition) {
      return false;
    }
    if (!clone_assign_target(path.target, &flattened.target)) {
      return false;
    }
    flattened.pulse_input = rename(path.pulse_input);
    auto find_pathpulse = [&](const std::string& input,
                              const std::string& output)
        -> const PathPulseSpec* {
      std::string key;
      if (!input.empty() && !output.empty()) {
        key = "PATHPULSE$" + input + "$" + output;
        auto it = module.path_pulses.find(key);
        if (it != module.path_pulses.end()) {
          return &it->second;
        }
      }
      if (!output.empty()) {
        key = "PATHPULSE$" + output;
        auto it = module.path_pulses.find(key);
        if (it != module.path_pulses.end()) {
          return &it->second;
        }
      }
      auto it = module.path_pulses.find("PATHPULSE$");
      if (it != module.path_pulses.end()) {
        return &it->second;
      }
      return nullptr;
    };
    const PathPulseSpec* pulse =
        find_pathpulse(path.pulse_input, path.target.lhs);
    if (pulse) {
      flattened.has_pulse = true;
      flattened.pulse_reject.min = clone_limit(pulse->reject.min);
      flattened.pulse_reject.typ = clone_limit(pulse->reject.typ);
      flattened.pulse_reject.max = clone_limit(pulse->reject.max);
      if ((pulse->reject.min && !flattened.pulse_reject.min) ||
          (pulse->reject.typ && !flattened.pulse_reject.typ) ||
          (pulse->reject.max && !flattened.pulse_reject.max)) {
        return false;
      }
      if (pulse->has_error) {
        flattened.has_pulse_error = true;
        flattened.pulse_error.min = clone_limit(pulse->error.min);
        flattened.pulse_error.typ = clone_limit(pulse->error.typ);
        flattened.pulse_error.max = clone_limit(pulse->error.max);
        if ((pulse->error.min && !flattened.pulse_error.min) ||
            (pulse->error.typ && !flattened.pulse_error.typ) ||
            (pulse->error.max && !flattened.pulse_error.max)) {
          return false;
        }
      }
    }
    flattened.delays.reserve(path.delays.size());
    for (const auto& delay : path.delays) {
      TimingCheckLimit cloned;
      cloned.min = clone_limit(delay.min);
      cloned.typ = clone_limit(delay.typ);
      cloned.max = clone_limit(delay.max);
      if ((delay.min && !cloned.min) || (delay.typ && !cloned.typ) ||
          (delay.max && !cloned.max)) {
        return false;
      }
      flattened.delays.push_back(std::move(cloned));
    }
    out->specify_paths.push_back(std::move(flattened));
  }

  struct ExpandedInstance {
    Instance instance;
    size_t array_slot = 0;
    size_t array_count = 1;
  };
  auto expand_instance_array =
      [&](const Instance& instance,
          std::vector<ExpandedInstance>* out_instances) -> bool {
    if (!out_instances) {
      return false;
    }
    if (!instance.has_array) {
      out_instances->push_back(ExpandedInstance{CloneInstance(instance), 0u, 1u});
      return true;
    }
    if (!instance.array_msb) {
      diagnostics->Add(Severity::kError,
                       "instance array requires msb expression");
      return false;
    }
    int64_t msb = 0;
    int64_t lsb = 0;
    if (!EvalConstExprWithParams(*instance.array_msb, params, &msb,
                                 diagnostics, "instance array msb")) {
      return false;
    }
    if (instance.array_lsb) {
      if (!EvalConstExprWithParams(*instance.array_lsb, params, &lsb,
                                   diagnostics, "instance array lsb")) {
        return false;
      }
    } else {
      lsb = msb;
    }
    std::vector<int64_t> indices;
    int64_t step = (msb <= lsb) ? 1 : -1;
    for (int64_t value = msb;; value += step) {
      indices.push_back(value);
      if (value == lsb) {
        break;
      }
    }
    const size_t count = indices.size();
    for (size_t slot = 0; slot < count; ++slot) {
      ExpandedInstance expanded;
      expanded.instance = CloneInstance(instance);
      expanded.instance.name =
          instance.name + "__" + std::to_string(indices[slot]);
      expanded.instance.has_array = false;
      expanded.instance.array_msb.reset();
      expanded.instance.array_lsb.reset();
      expanded.array_slot = slot;
      expanded.array_count = count;
      out_instances->push_back(std::move(expanded));
    }
    return true;
  };

  for (const auto& instance : module.instances) {
    std::vector<ExpandedInstance> expanded_instances;
    if (!expand_instance_array(instance, &expanded_instances)) {
      return false;
    }
    for (const auto& expanded : expanded_instances) {
      const Instance& inst = expanded.instance;
      const Module* child = FindModule(program, inst.module_name);
      if (!child) {
        diagnostics->Add(Severity::kError,
                         "unknown module '" + inst.module_name + "'");
        return false;
      }

      Instance effective_instance = CloneInstance(inst);
      std::vector<DefParam> child_defparams;
      if (!ApplyDefparamsToInstance(module.defparams, inst,
                                    &effective_instance, &child_defparams,
                                    diagnostics)) {
        return false;
      }
      if (inherited_defparams &&
          !ApplyDefparamsToInstance(*inherited_defparams, inst,
                                    &effective_instance, &child_defparams,
                                    diagnostics)) {
        return false;
      }

      ParamBindings child_params;
      if (!BuildParamBindings(*child, &effective_instance, &params,
                              &child_params, diagnostics)) {
        return false;
      }

      std::string child_prefix = prefix + inst.name + "__";
      std::string child_hier = hier_prefix + "." + inst.name;
      std::unordered_map<std::string, PortBinding> child_port_map;
      std::unordered_set<std::string> child_ports;
      std::unordered_map<std::string, PortDir> child_port_dirs;
      std::unordered_map<std::string, int> child_port_widths;
      std::unordered_map<std::string, bool> child_port_signed;
      std::unordered_map<std::string, bool> child_port_real;
      std::unordered_map<std::string, NetType> child_port_types;
      std::unordered_map<std::string, ChargeStrength> child_port_charge;
    for (const auto& port : child->ports) {
      int width = port.width;
      if (!ResolveRangeWidth(port.width, port.msb_expr, port.lsb_expr,
                             child_params, *child, &width, diagnostics,
                             "port '" + port.name + "'")) {
        return false;
      }
      NetType port_type = NetType::kWire;
      bool port_is_real = false;
      ChargeStrength port_charge = ChargeStrength::kNone;
      if (const Net* net = FindNet(*child, port.name)) {
        port_type = net->type;
        port_is_real = net->is_real;
        port_charge = net->charge;
      }
      child_ports.insert(port.name);
      child_port_dirs[port.name] = port.dir;
      child_port_widths[port.name] = width;
      child_port_signed[port.name] = port.is_signed;
      child_port_real[port.name] = port_is_real;
      child_port_types[port.name] = port_type;
      child_port_charge[port.name] = port_charge;
      child_port_map[port.name] = PortBinding{child_prefix + port.name};
    }
    auto resolve_connection_expr = [&](const Expr& expr,
                                       int port_width) -> std::unique_ptr<Expr> {
      auto resolved = CloneExprWithParams(expr, rename, params, &module,
                                          diagnostics, nullptr);
      if (!resolved) {
        return nullptr;
      }
      resolved = SimplifyExpr(std::move(resolved), *out);
      auto slice_concat =
          [&](const Expr& concat, int slice_msb,
              int slice_lsb) -> std::unique_ptr<Expr> {
        int total_width = ExprWidth(concat, *out);
        if (total_width <= 0) {
          return nullptr;
        }
        int cursor = total_width;
        std::vector<std::unique_ptr<Expr>> parts;
        for (const auto& element : concat.elements) {
          if (!element) {
            return nullptr;
          }
          int width = ExprWidth(*element, *out);
          if (width <= 0) {
            return nullptr;
          }
          int elem_msb = cursor - 1;
          int elem_lsb = cursor - width;
          cursor = elem_lsb;
          if (slice_msb < elem_lsb || slice_lsb > elem_msb) {
            continue;
          }
          int over_msb = std::min(slice_msb, elem_msb);
          int over_lsb = std::max(slice_lsb, elem_lsb);
          int local_msb = over_msb - elem_lsb;
          int local_lsb = over_lsb - elem_lsb;
          auto part = CloneExpr(*element);
          if (!part) {
            return nullptr;
          }
          if (!(local_msb == width - 1 && local_lsb == 0)) {
            part = MakeRangeSelectExpr(std::move(part), local_msb, local_lsb);
            if (local_msb == local_lsb) {
              part->has_range = false;
            }
          }
          parts.push_back(std::move(part));
        }
        if (parts.empty()) {
          return nullptr;
        }
        if (parts.size() == 1) {
          return std::move(parts[0]);
        }
        auto result = std::make_unique<Expr>();
        result->kind = ExprKind::kConcat;
        result->repeat = 1;
        for (auto& part : parts) {
          result->elements.push_back(std::move(part));
        }
        return result;
      };
      if (expanded.array_count > 1 && port_width > 0) {
        if (resolved->kind == ExprKind::kConcat && resolved->repeat == 1 &&
            resolved->elements.size() == expanded.array_count) {
          auto element = std::move(resolved->elements[expanded.array_slot]);
          if (!element) {
            return nullptr;
          }
          return SimplifyExpr(std::move(element), *out);
        }
        int expr_width = ExprWidth(*resolved, *out);
        int expected = static_cast<int>(expanded.array_count) * port_width;
        if (expr_width == expected) {
          int slice_msb =
              expected - 1 - static_cast<int>(expanded.array_slot) * port_width;
          int slice_lsb = slice_msb - port_width + 1;
          if (resolved->kind == ExprKind::kConcat && resolved->repeat == 1) {
            auto sliced = slice_concat(*resolved, slice_msb, slice_lsb);
            if (!sliced) {
              return nullptr;
            }
            return SimplifyExpr(std::move(sliced), *out);
          } else {
            auto sliced =
                MakeRangeSelectExpr(std::move(resolved), slice_msb, slice_lsb);
            if (port_width == 1) {
              sliced->has_range = false;
            }
            return SimplifyExpr(std::move(sliced), *out);
          }
        }
      }
      return resolved;
    };
    std::unordered_set<std::string> seen_ports;
    std::unordered_set<std::string> connected_ports;
    const bool positional = !inst.connections.empty() &&
                            !inst.connections.front().port.empty() &&
                            std::isdigit(static_cast<unsigned char>(
                                inst.connections.front().port[0]));
    size_t position = 0;
    for (const auto& connection : inst.connections) {
      std::string port_name;
      if (positional) {
        if (position >= child->ports.size()) {
          diagnostics->Add(Severity::kError,
                           "too many positional connections in instance '" +
                               inst.name + "'");
          return false;
        }
        port_name = child->ports[position].name;
        ++position;
      } else {
        port_name = connection.port;
      }

      if (child_ports.count(port_name) == 0) {
        diagnostics->Add(Severity::kError,
                         "unknown port '" + port_name +
                             "' in instance '" + inst.name + "'");
        return false;
      }
      if (seen_ports.count(port_name) > 0) {
        diagnostics->Add(Severity::kError,
                         "duplicate connection for port '" + port_name +
                             "' in instance '" + inst.name + "'");
        return false;
      }
      seen_ports.insert(port_name);
      if (!connection.expr) {
        continue;
      }
      connected_ports.insert(port_name);
      auto resolved_expr =
          resolve_connection_expr(*connection.expr,
                                  child_port_widths[port_name]);
      if (!resolved_expr) {
        return false;
      }
      const std::string& port_signal = child_port_map[port_name].signal;
      if (child_port_dirs[port_name] == PortDir::kInput) {
        Assign expr_assign;
        expr_assign.lhs = port_signal;
        expr_assign.is_implicit = true;
        expr_assign.origin_depth = origin_depth;
        expr_assign.rhs = std::move(resolved_expr);
        out->assigns.push_back(std::move(expr_assign));
        continue;
      }

      resolved_expr = SimplifyExpr(std::move(resolved_expr), *out);
      if (child_port_dirs[port_name] == PortDir::kInout) {
        // Both sides may drive: they are joined, bit by bit if need be.
        struct Bit {
          std::string name;
          int bit = 0;
        };
        std::vector<Bit> bits;  // from the right
        std::function<bool(const Expr&)> collect = [&](const Expr& expr) {
          if (expr.kind == ExprKind::kConcat && expr.repeat == 1 &&
              !expr.repeat_expr) {
            for (size_t i = expr.elements.size(); i-- > 0;) {
              if (!collect(*expr.elements[i])) {
                return false;
              }
            }
            return true;
          }
          if (expr.kind == ExprKind::kIdentifier) {
            const int width = SignalWidth(*out, expr.ident);
            for (int i = 0; i < width; ++i) {
              bits.push_back(Bit{expr.ident, i});
            }
            return width > 0 && !IsArrayNet(*out, expr.ident, nullptr);
          }
          if (!expr.base || expr.base->kind != ExprKind::kIdentifier ||
              IsArrayNet(*out, expr.base->ident, nullptr)) {
            return false;
          }
          int msb = 0;
          int lsb = 0;
          if (expr.kind == ExprKind::kSelect) {
            if (!ResolveSelectIndices(expr, params, &msb, &lsb, diagnostics,
                                      "inout port connection")) {
              return false;
            }
          } else if (expr.kind == ExprKind::kIndex && expr.index) {
            int64_t index = 0;
            if (!EvalConstExprWithParams(*expr.index, params, &index,
                                         diagnostics, "inout port index")) {
              return false;
            }
            msb = lsb = static_cast<int>(index);
          } else {
            return false;
          }
          for (int i = std::min(msb, lsb); i <= std::max(msb, lsb); ++i) {
            bits.push_back(Bit{expr.base->ident, i});
          }
          return true;
        };
        if (!collect(*resolved_expr)) {
          diagnostics->Add(Severity::kError,
                           "inout port '" + port_name + "' of instance '" +
                               inst.name + "' needs a net");
          return false;
        }
        const int width = child_port_widths[port_name];
        auto number = [](int value) {
          return std::shared_ptr<Expr>(MakeNumberExprSignedWidth(value, 32));
        };
        if (resolved_expr->kind == ExprKind::kIdentifier &&
            static_cast<int>(bits.size()) == width) {
          Switch join;
          join.a = port_signal;
          join.b = resolved_expr->ident;
          out->switches.push_back(std::move(join));
          continue;
        }
        for (int i = 0; i < width && i < static_cast<int>(bits.size()); ++i) {
          Switch join;
          join.a = port_signal;
          join.b = bits[static_cast<size_t>(i)].name;
          if (width > 1) {
            join.a_bit = number(i);
          }
          if (SignalWidth(*out, join.b) > 1) {
            join.b_bit = number(bits[static_cast<size_t>(i)].bit);
          }
          out->switches.push_back(std::move(join));
        }
        continue;
      }
      if (resolved_expr && resolved_expr->kind == ExprKind::kTernary &&
          resolved_expr->condition) {
        int64_t cond_value = 0;
        if (TryEvalConstExprWithParams(*resolved_expr->condition, params,
                                       &cond_value)) {
          if (cond_value != 0 && resolved_expr->then_expr) {
            resolved_expr = std::move(resolved_expr->then_expr);
          } else if (resolved_expr->else_expr) {
            resolved_expr = std::move(resolved_expr->else_expr);
          }
        }
      }

      if (resolved_expr->kind == ExprKind::kConcat) {
        struct ConcatTarget {
          std::string name;
          bool has_range = false;
          bool is_element = false;
          int msb = 0;
          int lsb = 0;
          int width = 0;
        };
        auto resolve_targets =
            [&](const Expr& expr, const auto& self,
                std::vector<ConcatTarget>* targets,
                int* total_width) -> bool {
          if (expr.kind == ExprKind::kConcat) {
            int repeat = 1;
            if (!ResolveRepeatCount(expr, params, &repeat, diagnostics,
                                    "output port concatenation")) {
              return false;
            }
            if (repeat != 1) {
              diagnostics->Add(Severity::kError,
                               "replication not allowed in output port connection");
              return false;
            }
            for (const auto& element : expr.elements) {
              if (!element) {
                diagnostics->Add(Severity::kError,
                                 "invalid concatenation element in output port connection");
                return false;
              }
              if (!self(*element, self, targets, total_width)) {
                return false;
              }
            }
            return true;
          }
          ConcatTarget target;
          if (expr.kind == ExprKind::kIdentifier) {
            target.name = expr.ident;
            target.width = ExprWidth(expr, module);
          } else if (expr.kind == ExprKind::kSelect && expr.base &&
                     expr.base->kind == ExprKind::kIdentifier) {
            target.name = expr.base->ident;
            int msb_local = 0;
            int lsb_local = 0;
            if (!ResolveSelectIndices(expr, params, &msb_local, &lsb_local,
                                      diagnostics, "output port connection")) {
              return false;
            }
            target.has_range = true;
            target.msb = msb_local;
            target.lsb = lsb_local;
            target.width = std::abs(msb_local - lsb_local) + 1;
          } else if (expr.kind == ExprKind::kIndex && expr.base &&
                     expr.base->kind == ExprKind::kIdentifier &&
                     expr.index) {
            int64_t index = 0;
            if (!EvalConstExprWithParams(*expr.index, params, &index,
                                         diagnostics,
                                         "output port connection index")) {
              return false;
            }
            target.name = expr.base->ident;
            target.has_range = true;
            target.msb = static_cast<int>(index);
            target.lsb = static_cast<int>(index);
            target.width = 1;
            if (IsArrayNet(*out, target.name, nullptr)) {
              target.is_element = true;
              target.width = SignalWidth(*out, target.name);
            }
          } else {
            diagnostics->Add(
                Severity::kError,
                "output port connections must be identifiers or constant selects in v0");
            return false;
          }
          if (target.width <= 0) {
            diagnostics->Add(Severity::kError,
                             "invalid concatenation element width");
            return false;
          }
          targets->push_back(std::move(target));
          *total_width += target.width;
          return true;
        };
        std::vector<ConcatTarget> targets;
        int total_width = 0;
        if (!resolve_targets(*resolved_expr, resolve_targets, &targets,
                             &total_width)) {
          return false;
        }
        int cursor = total_width;
        for (const auto& target : targets) {
          int rhs_msb = cursor - 1;
          int rhs_lsb = cursor - target.width;
          cursor = rhs_lsb;
          auto rhs = MakeRangeSelectExpr(
              MakeIdentifierExpr(port_signal), rhs_msb, rhs_lsb);
          if (target.width == 1) {
            rhs->has_range = false;
          }
          Assign out_assign;
          out_assign.lhs = target.name;
          out_assign.is_implicit = true;
          out_assign.origin_depth = origin_depth;
          if (target.is_element) {
            out_assign.lhs_elements.push_back(
                MakeNumberExprSignedWidth(target.msb, 32));
          } else if (target.has_range) {
            out_assign.lhs_has_range = true;
            out_assign.lhs_msb = target.msb;
            out_assign.lhs_lsb = target.lsb;
          }
          out_assign.rhs = std::move(rhs);
          out->assigns.push_back(std::move(out_assign));
        }
        continue;
      }

      std::string base_name;
      int msb = 0;
      int lsb = 0;
      if (resolved_expr->kind == ExprKind::kIdentifier) {
        base_name = resolved_expr->ident;
      } else if (resolved_expr->kind == ExprKind::kSelect &&
          resolved_expr->base &&
          resolved_expr->base->kind == ExprKind::kIdentifier) {
        base_name = resolved_expr->base->ident;
        if (!ResolveSelectIndices(*resolved_expr, params, &msb, &lsb,
                                  diagnostics, "port connection")) {
          return false;
        }
      } else if (resolved_expr->kind == ExprKind::kIndex &&
                 resolved_expr->base &&
                 resolved_expr->base->kind == ExprKind::kIdentifier &&
                 resolved_expr->index) {
        base_name = resolved_expr->base->ident;
        int64_t index = 0;
        if (!EvalConstExprWithParams(*resolved_expr->index, params, &index,
                                     diagnostics, "port connection index")) {
          return false;
        }
        msb = static_cast<int>(index);
        lsb = static_cast<int>(index);
      } else {
        diagnostics->Add(
            Severity::kError,
            "output port connections must be identifiers or constant selects in v0");
        return false;
      }
      Assign out_assign;
      out_assign.lhs = base_name;
      out_assign.is_implicit = true;
      out_assign.origin_depth = origin_depth;
      if (resolved_expr->kind == ExprKind::kIndex &&
          IsArrayNet(*out, base_name, nullptr)) {
        out_assign.lhs_elements.push_back(MakeNumberExprSignedWidth(msb, 32));
      } else if (resolved_expr->kind != ExprKind::kIdentifier) {
        out_assign.lhs_has_range = true;
        out_assign.lhs_msb = msb;
        out_assign.lhs_lsb = lsb;
      }
      auto rhs = std::make_unique<Expr>();
      rhs->kind = ExprKind::kIdentifier;
      rhs->ident = port_signal;
      out_assign.rhs = std::move(rhs);
      out->assigns.push_back(std::move(out_assign));
    }

    for (const auto& port : child->ports) {
      std::string port_name = port.name;
      std::string port_net = child_prefix + port_name;
      NetType type = child_port_types[port_name];
      if (!AddFlatNet(port_net, child_port_widths[port_name],
                      child_port_signed[port_name], type,
                      child_port_charge[port_name], {},
                      child_port_real[port_name],
                      child_hier + "." + port_name, out, net_names,
                      flat_to_hier, diagnostics)) {
        return false;
      }
      if (connected_ports.count(port_name) == 0) {
        if (port.dir == PortDir::kInput) {
          std::string default_label;
          Assign default_assign;
          default_assign.lhs = port_net;
          default_assign.is_implicit = true;
          default_assign.origin_depth = origin_depth;
          switch (module.unconnected_drive) {
            case UnconnectedDrive::kPull0:
              default_label = "pull0";
              default_assign.rhs = MakeNumberExpr(0u);
              default_assign.has_strength = true;
              default_assign.strength0 = Strength::kPull;
              default_assign.strength1 = Strength::kHighZ;
              break;
            case UnconnectedDrive::kPull1:
              default_label = "pull1";
              default_assign.rhs = MakeNumberExpr(1u);
              default_assign.has_strength = true;
              default_assign.strength0 = Strength::kHighZ;
              default_assign.strength1 = Strength::kPull;
              break;
            case UnconnectedDrive::kNone:
              default_label = enable_4state ? "Z" : "0";
              default_assign.rhs =
                  enable_4state
                      ? MakeAllZExpr(child_port_widths[port_name])
                      : MakeNumberExpr(0u);
              break;
          }
          diagnostics->Add(Severity::kWarning,
                           "unconnected input '" + port.name +
                               "' in instance '" + inst.name +
                               "' (defaulting to " + default_label + ")");
          out->assigns.push_back(std::move(default_assign));
        } else {
          diagnostics->Add(Severity::kWarning,
                           "unconnected output '" + port.name +
                               "' in instance '" + inst.name + "'");
        }
      }
    }

    const std::vector<DefParam>* child_defparam_ptr =
        child_defparams.empty() ? nullptr : &child_defparams;
    if (!InlineModule(program, *child, child_prefix, child_hier, child_params,
                      child_port_map, out, diagnostics, stack, net_names,
                      flat_to_hier, enable_4state, child_defparam_ptr)) {
      return false;
    }
    }
  }

  g_task_renames = prev_task_renames;
  g_scope_path = prev_scope_path;
  stack->erase(module.name);
  return true;
}

/// Is there a driver at all? Null: always. Else an expression that is 0 where
/// the value is z.
std::unique_ptr<Expr> DrivenExpr(const Expr& expr) {
  switch (expr.kind) {
    case ExprKind::kNumber: {
      const int width = expr.has_width && expr.number_width > 0
                            ? std::min(expr.number_width, 64)
                            : 32;
      if (expr.z_bits != 0u &&
          (expr.z_bits & MaskForWidth64(width)) == MaskForWidth64(width)) {
        return MakeNumberExprWidth(0u, 1);
      }
      return nullptr;
    }
    case ExprKind::kConcat: {
      for (const auto& element : expr.elements) {
        auto driven = DrivenExpr(*element);
        if (!driven || driven->kind != ExprKind::kNumber) {
          return nullptr;
        }
      }
      return MakeNumberExprWidth(0u, 1);
    }
    case ExprKind::kUnary:
      return expr.unary_op == 'K' && expr.operand ? DrivenExpr(*expr.operand)
                                                  : nullptr;
    case ExprKind::kTernary: {
      auto then_driven = DrivenExpr(*expr.then_expr);
      auto else_driven = DrivenExpr(*expr.else_expr);
      if (!then_driven && !else_driven) {
        return nullptr;
      }
      auto one = [] { return MakeNumberExprWidth(1u, 1); };
      return MakeTernaryExpr(gpga::CloneExpr(*expr.condition),
                             then_driven ? std::move(then_driven) : one(),
                             else_driven ? std::move(else_driven) : one());
    }
    default:
      return nullptr;
  }
}

/// "(a => y) = 3;": the module works y out as ever, and the world outside sees
/// it later. Which path counts: the one whose input changed last, and of several
/// the fastest.
class PathDelays {
 public:
  PathDelays(Module* flat, bool enable_4state)
      : flat_(flat), four_state_(enable_4state) {
    if (const char* env = std::getenv("METALFPGA_SPECIFY_DELAY_SELECT")) {
      which_ = env[0] == 'f' || env[0] == 'F' ||
                       std::string(env).substr(0, 3) == "min"
                   ? 0
               : env[0] == 's' || env[0] == 'S' ||
                       std::string(env).substr(0, 3) == "max"
                   ? 2
                   : 1;
    }
  }

  void Run() {
    std::vector<SpecifyPath> paths = std::move(flat_->specify_paths);
    flat_->specify_paths.clear();
    std::vector<std::string> order;
    std::unordered_map<std::string, std::vector<const SpecifyPath*>> by_output;
    for (const auto& path : paths) {
      if (path.input_event.expr && !path.delays.empty() &&
          FindNet(*flat_, path.target.lhs)) {
        auto& list = by_output[path.target.lhs];
        if (list.empty()) {
          order.push_back(path.target.lhs);
        }
        list.push_back(&path);
      }
    }
    for (const auto& output : order) {
      Delay(output, by_output[output]);
    }
  }

 private:
  using ExprPtr = std::unique_ptr<Expr>;

  std::string AddNet(const std::string& name, NetType type, int width) {
    Net net;
    net.name = name;
    net.type = type;
    net.width = width;
    flat_->nets.push_back(std::move(net));
    return name;
  }

  static ExprPtr Bit(char value) {
    auto bit = MakeNumberExprWidth(value == '1' ? 1u : 0u, 1);
    bit->has_base = true;
    bit->base_char = 'b';
    if (value == 'x') {
      bit->x_bits = 1u;
    } else if (value == 'z') {
      bit->z_bits = 1u;
    }
    return bit;
  }

  static ExprPtr Is(const std::string& name, char value) {
    return MakeBinaryExpr('C', MakeIdentifierExpr(name), Bit(value));
  }

  static ExprPtr Select(const Expr& value, int bit) {
    auto select = std::make_unique<Expr>();
    select->kind = ExprKind::kSelect;
    select->base = gpga::CloneExpr(value);
    select->msb = select->lsb = bit;
    select->msb_expr = MakeNumberExpr(static_cast<uint64_t>(bit));
    select->lsb_expr = MakeNumberExpr(static_cast<uint64_t>(bit));
    return select;
  }

  static Statement Set(const std::string& name, ExprPtr value) {
    Statement stmt;
    stmt.kind = StatementKind::kAssign;
    stmt.assign.lhs = name;
    stmt.assign.rhs = std::move(value);
    stmt.assign.nonblocking = false;
    return stmt;
  }

  static Statement If(ExprPtr condition, std::vector<Statement> body) {
    Statement stmt;
    stmt.kind = StatementKind::kIf;
    stmt.condition = std::move(condition);
    stmt.then_branch = std::move(body);
    return stmt;
  }

  static ExprPtr Extreme(char op, const Expr& a, const Expr& b) {
    return MakeTernaryExpr(
        MakeBinaryExpr(op, gpga::CloneExpr(a), gpga::CloneExpr(b)),
        gpga::CloneExpr(a), gpga::CloneExpr(b));
  }

  const Expr& Number(const SpecifyPath& path, size_t index) const {
    static const std::unique_ptr<Expr> zero = MakeNumberExprWidth(0u, 64);
    const TimingCheckLimit& limit = path.delays[index];
    const std::unique_ptr<Expr>* choices[] = {&limit.min, &limit.typ,
                                              &limit.max};
    for (const int i : {which_, 1, 0, 2}) {
      if (*choices[i]) {
        return **choices[i];
      }
    }
    return *zero;
  }

  /// The delay from one of 0, 1, z to another, by the count of delays given.
  const Expr& Known(const SpecifyPath& path, char from, char to) const {
    const size_t count = path.delays.size();
    if (count == 1) {
      return Number(path, 0);
    }
    if (count == 2) {
      return Number(path, to == '1' || (from == '0' && to == 'z') ? 0 : 1);
    }
    if (count < 6) {
      return Number(path, to == '1' ? 0 : to == '0' ? 1 : 2);
    }
    const std::string key = {from, to};
    const char* const order[] = {"01", "10", "0z", "z1", "1z", "z0"};
    for (size_t i = 0; i < 6; ++i) {
      if (key == order[i]) {
        return Number(path, i);
      }
    }
    return Number(path, 0);
  }

  ExprPtr Between(const SpecifyPath& path, const std::string& from,
                  const std::string& to) const {
    if (path.delays.size() == 1) {
      return gpga::CloneExpr(Number(path, 0));
    }
    if (!four_state_) {
      return MakeTernaryExpr(Is(to, '1'), gpga::CloneExpr(Known(path, '0', '1')),
                             gpga::CloneExpr(Known(path, '1', '0')));
    }
    ExprPtr out = gpga::CloneExpr(Number(path, 0));
    auto choose = [&](char a, char b, const Expr& delay) {
      out = MakeTernaryExpr(MakeBinaryExpr('A', Is(from, a), Is(to, b)),
                            gpga::CloneExpr(delay), std::move(out));
    };
    const std::string known = "01z";
    for (const char a : known) {
      for (const char b : known) {
        if (a != b) {
          choose(a, b, Known(path, a, b));
        }
      }
    }
    const char* const with_x[] = {"0x", "x1", "1x", "x0", "xz", "zx"};
    for (size_t i = 0; i < 6; ++i) {
      const char a = with_x[i][0];
      const char b = with_x[i][1];
      if (path.delays.size() >= 12) {
        choose(a, b, Number(path, 6u + i));
        continue;
      }
      // To x as fast as to any other value; from x as slow as from any.
      ExprPtr most;
      for (const char other : known) {
        if (other == (b == 'x' ? a : b)) {
          continue;
        }
        const Expr& delay =
            b == 'x' ? Known(path, a, other) : Known(path, other, b);
        most = most ? Extreme(b == 'x' ? '<' : '>', *most, delay)
                    : gpga::CloneExpr(delay);
      }
      choose(a, b, *most);
    }
    return out;
  }

  void Delay(const std::string& output,
             const std::vector<const SpecifyPath*>& paths) {
    const Net* net = FindNet(*flat_, output);
    const int width = std::max(net->width, 1);
    const bool is_reg = net->type == NetType::kReg;
    const std::string base = "__gpga_path" + std::to_string(count_++);
    // What the module works out: a wire gets it under another name, so that the
    // output itself is late; a variable stays, and the port shows the late one.
    std::string source = output;
    const std::string late = AddNet(base + "_late", NetType::kReg, width);
    if (is_reg) {
      for (auto& assign : flat_->assigns) {
        if (assign.is_implicit && assign.rhs &&
            assign.rhs->kind == ExprKind::kIdentifier &&
            assign.rhs->ident == output) {
          assign.rhs->ident = late;
        }
      }
    } else {
      source = AddNet(base + "_now", NetType::kWire, width);
      for (auto& assign : flat_->assigns) {
        if (assign.lhs == output) {
          assign.lhs = source;
        }
      }
      Assign show;
      show.lhs = output;
      show.rhs = MakeIdentifierExpr(late);
      show.is_implicit = true;
      flat_->assigns.push_back(std::move(show));
    }
    std::vector<std::string> pieces;
    for (int bit = 0; bit < width; ++bit) {
      pieces.push_back(DelayBit(base + "_" + std::to_string(bit), source, width,
                                bit, paths));
    }
    Statement join;
    join.kind = StatementKind::kAssign;
    join.assign.lhs = late;
    join.assign.nonblocking = false;
    if (width == 1) {
      join.assign.rhs = MakeIdentifierExpr(pieces[0]);
    } else {
      join.assign.rhs = std::make_unique<Expr>();
      join.assign.rhs->kind = ExprKind::kConcat;
      for (size_t i = pieces.size(); i-- > 0;) {
        join.assign.rhs->elements.push_back(MakeIdentifierExpr(pieces[i]));
      }
    }
    for (auto& known : flat_->nets) {
      if (known.name == late) {
        known.type = NetType::kWire;
      }
    }
    Assign all;
    all.lhs = late;
    all.rhs = std::move(join.assign.rhs);
    all.is_implicit = true;
    flat_->assigns.push_back(std::move(all));
  }

  std::string DelayBit(const std::string& base, const std::string& output,
                       int width, int bit,
                       const std::vector<const SpecifyPath*>& paths) {
    const std::string late = AddNet(base + "_late", NetType::kReg, 1);
    const std::string now = AddNet(base + "_now", NetType::kWire, 1);
    const std::string aim = AddNet("__gpga_held" + base + "_aim",
                                   NetType::kReg, 1);
    const std::string last = AddNet("__gpga_held" + base + "_last",
                                    NetType::kReg, 64);
    const std::string wait = AddNet("__gpga_held" + base + "_wait",
                                    NetType::kReg, 64);
    Assign follow;
    follow.lhs = now;
    follow.rhs = width == 1 ? MakeIdentifierExpr(output)
                            : Select(*MakeIdentifierExpr(output), bit);
    follow.is_implicit = true;
    flat_->assigns.push_back(std::move(follow));

    Statement event;
    event.kind = StatementKind::kEventControl;
    auto wake = [&](ExprPtr expr) {
      EventItem item;
      item.expr = std::move(expr);
      event.event_items.push_back(std::move(item));
    };
    wake(MakeIdentifierExpr(now));
    std::vector<Statement> body;
    std::vector<Statement> start;
    struct Active {
      const SpecifyPath* path;
      std::string time;
      ExprPtr when;
    };
    std::vector<Active> active;
    std::unordered_map<std::string, std::vector<const Expr*>> conditions;
    for (const auto* path : paths) {
      if (path->is_conditional && !path->is_ifnone && path->condition) {
        conditions[Key(*path)].push_back(path->condition.get());
      }
    }
    for (size_t i = 0; i < paths.size(); ++i) {
      const SpecifyPath& path = *paths[i];
      const SequentialAssign& target = path.target;
      if (target.lhs_has_range && !target.lhs_indexed_range &&
          (bit < std::min(target.lhs_msb, target.lhs_lsb) ||
           bit > std::max(target.lhs_msb, target.lhs_lsb))) {
        continue;
      }
      if (target.lhs_index) {
        int64_t index = 0;
        if (gpga::EvalConstExpr(*target.lhs_index, {}, &index, nullptr) &&
            index != bit) {
          continue;
        }
      }
      const std::string number = std::to_string(i);
      ExprPtr input = gpga::CloneExpr(*path.input_event.expr);
      int input_width = std::max(ExprWidth(*input, *flat_), 1);
      if (path.kind == SpecifyPathKind::kParallel && input_width > 1 &&
          input_width == width) {
        input = Select(*input, bit);
        input_width = 1;
      }
      const std::string seen = AddNet("__gpga_held" + base + "_seen" + number,
                                      NetType::kReg, input_width);
      const std::string time = AddNet("__gpga_held" + base + "_time" + number,
                                      NetType::kReg, 64);
      start.push_back(Set(time, MakeNumberExprWidth(0u, 64)));
      ExprPtr changed = MakeUnaryExpr(
          '!', MakeBinaryExpr('C', gpga::CloneExpr(*input),
                              MakeIdentifierExpr(seen)));
      if (path.input_event.edge == EventEdgeKind::kPosedge ||
          path.input_event.edge == EventEdgeKind::kNegedge) {
        const bool up = path.input_event.edge == EventEdgeKind::kPosedge;
        ExprPtr from = Is(seen, up ? '0' : '1');
        ExprPtr to = MakeBinaryExpr('C', gpga::CloneExpr(*input),
                                    Bit(up ? '1' : '0'));
        changed = MakeBinaryExpr(
            'A', std::move(changed),
            MakeBinaryExpr('O', std::move(from), std::move(to)));
      }
      std::vector<Statement> note;
      auto tick = std::make_unique<Expr>();
      tick->kind = ExprKind::kCall;
      tick->ident = "$time";
      note.push_back(Set(time, std::move(tick)));
      body.push_back(If(std::move(changed), std::move(note)));
      body.push_back(Set(seen, gpga::CloneExpr(*input)));
      wake(std::move(input));
      Active entry;
      entry.path = &path;
      entry.time = time;
      if (path.is_ifnone) {
        for (const auto* condition : conditions[Key(path)]) {
          ExprPtr none = MakeUnaryExpr(
              '!', MakeUnaryExpr('!', gpga::CloneExpr(*condition)));
          none = MakeUnaryExpr(
              '!', MakeBinaryExpr('C', std::move(none), Bit('1')));
          entry.when = entry.when ? MakeBinaryExpr('A', std::move(entry.when),
                                                   std::move(none))
                                  : std::move(none);
        }
      } else if (path.condition) {
        entry.when = MakeBinaryExpr(
            'C',
            MakeUnaryExpr('!',
                          MakeUnaryExpr('!', gpga::CloneExpr(*path.condition))),
            Bit('1'));
      }
      active.push_back(std::move(entry));
    }
    auto also = [](const ExprPtr& when, ExprPtr condition) {
      return when ? MakeBinaryExpr('A', gpga::CloneExpr(*when),
                                   std::move(condition))
                  : std::move(condition);
    };
    std::vector<Statement> hand;
    hand.push_back(Set(last, MakeNumberExprWidth(0u, 64)));
    for (const auto& entry : active) {
      std::vector<Statement> later;
      later.push_back(Set(last, MakeIdentifierExpr(entry.time)));
      hand.push_back(If(also(entry.when,
                             MakeBinaryExpr('>', MakeIdentifierExpr(entry.time),
                                            MakeIdentifierExpr(last))),
                        std::move(later)));
    }
    hand.push_back(Set(wait, MakeNumberExprWidth(~0ull, 64)));
    for (const auto& entry : active) {
      ExprPtr delay = Between(*entry.path, aim, now);
      std::vector<Statement> faster;
      faster.push_back(Set(wait, gpga::CloneExpr(*delay)));
      hand.push_back(
          If(also(entry.when,
                  MakeBinaryExpr(
                      'A',
                      MakeBinaryExpr('E', MakeIdentifierExpr(entry.time),
                                     MakeIdentifierExpr(last)),
                      MakeBinaryExpr('<', gpga::CloneExpr(*delay),
                                     MakeIdentifierExpr(wait)))),
             std::move(faster)));
    }
    std::vector<Statement> none;
    none.push_back(Set(wait, MakeNumberExprWidth(0u, 64)));
    hand.push_back(If(MakeBinaryExpr('E', MakeIdentifierExpr(wait),
                                     MakeNumberExprWidth(~0ull, 64)),
                      std::move(none)));
    hand.push_back(Set(aim, MakeIdentifierExpr(now)));
    Statement over = Set(late, MakeIdentifierExpr(now));
    over.assign.nonblocking = true;
    over.assign.is_inertial = true;
    over.assign.delay = MakeIdentifierExpr(wait);
    hand.push_back(std::move(over));
    body.push_back(If(MakeUnaryExpr('!', MakeBinaryExpr(
                                             'C', MakeIdentifierExpr(now),
                                             MakeIdentifierExpr(aim))),
                      std::move(hand)));
    Statement forever;
    forever.kind = StatementKind::kForever;
    forever.forever_body = std::move(body);
    forever.forever_body.push_back(std::move(event));
    AlwaysBlock process;
    process.edge = EdgeKind::kInitial;
    process.statements = std::move(start);
    process.statements.push_back(std::move(forever));
    flat_->always_blocks.push_back(std::move(process));
    return late;
  }

  static std::string Key(const SpecifyPath& path) {
    std::string key = path.target.lhs + "|";
    std::unordered_set<std::string> names;
    CollectIdentifiers(*path.input_event.expr, &names);
    std::vector<std::string> sorted(names.begin(), names.end());
    std::sort(sorted.begin(), sorted.end());
    for (const auto& name : sorted) {
      key += name + ",";
    }
    return key + std::to_string(static_cast<int>(path.input_event.edge));
  }

  Module* flat_;
  bool four_state_;
  int which_ = 1;
  int count_ = 0;
};

/// Gates, nets and assigns with a delay become a process: it waits for a new
/// value, hands it over after the delay, and takes back the one that is still on
/// its way (inertial delay). The driver itself then follows a register.
class DelayLowering {
 public:
  explicit DelayLowering(Module* flat) : flat_(flat) {
    for (const auto& net : flat->nets) {
      widths_[net.name] = net.width;
      if (net.delay) {
        net_delays_[net.name] = net.delay;
      }
    }
    for (const auto& port : flat->ports) {
      widths_[port.name] = port.width;
    }
  }

  void Run() {
    const size_t count = flat_->assigns.size();
    for (size_t i = 0; i < count; ++i) {
      DriveDelay delay = flat_->assigns[i].delay;
      flat_->assigns[i].delay = DriveDelay{};
      auto net_delay = net_delays_.find(flat_->assigns[i].lhs);
      if (net_delay != net_delays_.end()) {
        delay = Sum(delay, net_delay->second);
      }
      if (delay && flat_->assigns[i].rhs) {
        Lower(i, delay);
      }
    }
    for (auto& assign : assigns_) {
      flat_->assigns.push_back(std::move(assign));
    }
    for (auto& net : nets_) {
      flat_->nets.push_back(std::move(net));
    }
  }

 private:
  using ExprPtr = std::unique_ptr<Expr>;

  static DriveDelay Sum(const DriveDelay& a, const DriveDelay& b) {
    if (!a || !b) {
      return a ? a : b;
    }
    auto pick = [](const DriveDelay& d, int which) -> const Expr& {
      if (which == 1 && d.fall) {
        return *d.fall;
      }
      if (which == 2 && d.off) {
        return *d.off;
      }
      return *d.rise;
    };
    DriveDelay out;
    auto add = [&](int which) {
      return std::shared_ptr<Expr>(
          MakeBinaryExpr('+', gpga::CloneExpr(pick(a, which)),
                         gpga::CloneExpr(pick(b, which))));
    };
    out.rise = add(0);
    if (a.fall || b.fall) {
      out.fall = add(1);
    }
    if (a.off || b.off) {
      out.off = add(2);
    }
    return out;
  }

  static ExprPtr Smaller(const Expr& a, const Expr& b) {
    return MakeTernaryExpr(
        MakeBinaryExpr('<', gpga::CloneExpr(a), gpga::CloneExpr(b)),
        gpga::CloneExpr(a), gpga::CloneExpr(b));
  }

  static ExprPtr Is(const std::string& name, uint64_t value, int width) {
    return MakeBinaryExpr('C', MakeIdentifierExpr(name),
                          MakeNumberExprWidth(value, width));
  }

  std::string AddNet(const std::string& name, NetType type, int width) {
    Net net;
    net.name = name;
    net.type = type;
    net.width = width;
    nets_.push_back(std::move(net));
    return name;
  }

  void AddAssign(const std::string& lhs, ExprPtr rhs) {
    Assign assign;
    assign.lhs = lhs;
    assign.rhs = std::move(rhs);
    assign.is_implicit = true;
    assigns_.push_back(std::move(assign));
  }

  /// How long the value that waits in `in` takes.
  static ExprPtr Choose(const DriveDelay& delay, const std::string& in,
                        int width, const std::string& driven) {
    const Expr& rise = *delay.rise;
    const Expr& fall = delay.fall ? *delay.fall : rise;
    ExprPtr least = delay.fall ? Smaller(rise, fall) : gpga::CloneExpr(rise);
    if (delay.off) {
      ExprPtr both = std::move(least);
      least = Smaller(*both, *delay.off);
    }
    ExprPtr out;
    if (!delay.fall) {
      out = gpga::CloneExpr(rise);
    } else if (width == 1) {
      out = MakeTernaryExpr(
          Is(in, 1u, 1), gpga::CloneExpr(rise),
          MakeTernaryExpr(Is(in, 0u, 1), gpga::CloneExpr(fall),
                          gpga::CloneExpr(*least)));
    } else {
      out = MakeTernaryExpr(Is(in, 0u, width), gpga::CloneExpr(fall),
                            gpga::CloneExpr(rise));
    }
    if (!driven.empty() && delay.fall) {
      out = MakeTernaryExpr(
          Is(driven, 0u, 1),
          delay.off ? gpga::CloneExpr(*delay.off) : std::move(least),
          std::move(out));
    }
    return out;
  }

  void Lower(size_t index, const DriveDelay& delay) {
    Assign& assign = flat_->assigns[index];
    const int width = assign.lhs_has_range
                          ? std::abs(assign.lhs_msb - assign.lhs_lsb) + 1
                          : widths_[assign.lhs];
    if (width <= 0) {
      return;
    }
    const std::string base = "__gpga_delay" + std::to_string(index);
    const std::string in = AddNet(base + "_in", NetType::kWire, width);
    // The queue of delayed values holds 64 bits each: wide ones go in pieces.
    std::vector<std::pair<std::string, std::string>> parts;
    ExprPtr late;
    if (width <= 64) {
      parts.emplace_back(in, AddNet(base, NetType::kReg, width));
      late = MakeIdentifierExpr(base);
    } else {
      late = std::make_unique<Expr>();
      late->kind = ExprKind::kConcat;
      for (int lo = ((width - 1) / 64) * 64; lo >= 0; lo -= 64) {
        const int hi = std::min(lo + 63, width - 1);
        const std::string piece = base + "_" + std::to_string(lo);
        AddNet(piece + "_in", NetType::kWire, hi - lo + 1);
        AddNet(piece, NetType::kReg, hi - lo + 1);
        auto bits = std::make_unique<Expr>();
        bits->kind = ExprKind::kSelect;
        bits->base = MakeIdentifierExpr(in);
        bits->has_range = true;
        bits->msb = hi;
        bits->lsb = lo;
        bits->msb_expr = MakeNumberExpr(static_cast<uint64_t>(hi));
        bits->lsb_expr = MakeNumberExpr(static_cast<uint64_t>(lo));
        AddAssign(piece + "_in", std::move(bits));
        parts.emplace_back(piece + "_in", piece);
        late->elements.push_back(MakeIdentifierExpr(piece));
      }
    }
    std::string driven_in;
    if (ExprPtr driven = DrivenExpr(*assign.rhs)) {
      driven_in = AddNet(base + "_on_in", NetType::kWire, 1);
      const std::string driven_late = AddNet(base + "_on", NetType::kReg, 1);
      AddAssign(driven_in, std::move(driven));
      parts.emplace_back(driven_in, driven_late);
      auto bit = MakeNumberExprWidth(0u, 1);
      bit->z_bits = 1u;
      bit->has_base = true;
      auto nothing = std::make_unique<Expr>();
      nothing->kind = ExprKind::kConcat;
      nothing->repeat = width;
      nothing->elements.push_back(std::move(bit));
      late = MakeTernaryExpr(MakeIdentifierExpr(driven_late), std::move(late),
                             std::move(nothing));
    }
    AddAssign(in, std::move(assign.rhs));
    assign.rhs = std::move(late);

    Statement forever;
    forever.kind = StatementKind::kForever;
    Statement wait;
    wait.kind = StatementKind::kEventControl;
    for (const auto& part : parts) {
      Statement hand_over;
      hand_over.kind = StatementKind::kAssign;
      hand_over.assign.lhs = part.second;
      hand_over.assign.rhs = MakeIdentifierExpr(part.first);
      hand_over.assign.delay = Choose(delay, in, width, driven_in);
      hand_over.assign.nonblocking = true;
      hand_over.assign.is_inertial = true;
      forever.forever_body.push_back(std::move(hand_over));
      if (parts.size() == 1) {
        wait.event_expr = MakeIdentifierExpr(part.first);
      } else {
        EventItem item;
        item.expr = MakeIdentifierExpr(part.first);
        wait.event_items.push_back(std::move(item));
      }
    }
    forever.forever_body.push_back(std::move(wait));
    AlwaysBlock process;
    process.edge = EdgeKind::kInitial;
    process.statements.push_back(std::move(forever));
    flat_->always_blocks.push_back(std::move(process));
  }

  Module* flat_;
  std::unordered_map<std::string, int> widths_;
  std::unordered_map<std::string, DriveDelay> net_delays_;
  std::vector<Assign> assigns_;
  std::vector<Net> nets_;
};

/// $displayh, $writeo, $fstrobeb, ...: the plain task, with a format of its own
/// in front of every value that no format asks for.
/// $display("%d", "A") shows 65: a text that is asked for as a number is one.
void TextsAsNumbers(std::vector<std::unique_ptr<Expr>>* args, size_t first) {
  std::vector<char> asked;
  size_t next = 0;
  for (size_t i = first; i < args->size(); ++i) {
    std::unique_ptr<Expr>& arg = (*args)[i];
    if (next < asked.size()) {
      const char kind = static_cast<char>(std::tolower(asked[next++]));
      if (!arg || arg->kind != ExprKind::kString || kind == 's' ||
          arg->string_value.empty()) {
        continue;
      }
      auto all = std::make_unique<Expr>();
      all->kind = ExprKind::kConcat;
      for (const char letter : arg->string_value) {
        auto byte =
            MakeNumberExprWidth(static_cast<unsigned char>(letter), 8);
        byte->has_base = true;
        all->elements.push_back(std::move(byte));
      }
      arg = std::move(all);
      continue;
    }
    if (!arg || arg->kind != ExprKind::kString) {
      continue;
    }
    asked.clear();
    next = 0;
    const std::string& text = arg->string_value;
    for (size_t c = 0; c < text.size(); ++c) {
      if (text[c] != '%') {
        continue;
      }
      do {
        ++c;
      } while (c < text.size() && (std::isdigit(text[c]) != 0 ||
                                   text[c] == '.' || text[c] == '-'));
      if (c < text.size() && std::strchr("%mMlL", text[c]) == nullptr) {
        asked.push_back(text[c]);
      }
    }
  }
}

void LowerDisplayRadix(std::vector<Statement>* statements) {
  static const std::unordered_set<std::string> kTasks = {
      "$display", "$write", "$strobe", "$monitor",
      "$fdisplay", "$fwrite", "$fstrobe", "$fmonitor"};
  for (auto& stmt : *statements) {
    const std::string& name = stmt.task_name;
    if (stmt.kind == StatementKind::kTaskCall && name.size() > 2 &&
        std::strchr("bho", name.back()) != nullptr &&
        kTasks.count(name.substr(0, name.size() - 1)) > 0) {
      const std::string format = std::string("%") + name.back();
      const size_t first = name[1] == 'f' ? 1u : 0u;
      std::vector<std::unique_ptr<Expr>> args;
      size_t asked = first;
      for (auto& arg : stmt.task_args) {
        if (arg && arg->kind == ExprKind::kString && asked == 0) {
          const std::string& text = arg->string_value;
          for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] != '%') {
              continue;
            }
            do {
              ++i;
            } while (i < text.size() && (std::isdigit(text[i]) != 0 ||
                                         text[i] == '.' || text[i] == '-'));
            if (i < text.size() && text[i] != '%' && text[i] != 'm' &&
                text[i] != 'M') {
              ++asked;
            }
          }
        } else if (asked > 0) {
          --asked;
        } else {
          auto own = std::make_unique<Expr>();
          own->kind = ExprKind::kString;
          own->string_value = format;
          args.push_back(std::move(own));
        }
        args.push_back(std::move(arg));
      }
      stmt.task_args = std::move(args);
      stmt.task_name.pop_back();
    }
    if (stmt.kind == StatementKind::kTaskCall && kTasks.count(name) > 0) {
      TextsAsNumbers(&stmt.task_args, name[1] == 'f' ? 1u : 0u);
    }
    for (auto& item : stmt.case_items) {
      LowerDisplayRadix(&item.body);
    }
    for (auto* body :
         {&stmt.for_body, &stmt.while_body, &stmt.repeat_body, &stmt.delay_body,
          &stmt.event_body, &stmt.wait_body, &stmt.forever_body,
          &stmt.fork_branches, &stmt.then_branch, &stmt.else_branch,
          &stmt.block, &stmt.default_branch}) {
      LowerDisplayRadix(body);
    }
  }
}

/// "{a, b} = {b, a}" and "a = @(posedge clk) b" read their right side before
/// they write or wait. Where that can make a difference the value goes through
/// a register of its own first.
class HeldValues {
 public:
  explicit HeldValues(Module* flat) : flat_(flat) {}

  void Run() {
    for (auto& block : flat_->always_blocks) {
      Visit(&block.statements);
    }
    for (auto& task : flat_->tasks) {
      Visit(&task.body);
    }
    for (auto& net : nets_) {
      flat_->nets.push_back(std::move(net));
    }
  }

 private:
  static std::vector<std::vector<Statement>*> Bodies(Statement* stmt) {
    return {&stmt->for_body,     &stmt->while_body,    &stmt->repeat_body,
            &stmt->delay_body,   &stmt->event_body,    &stmt->wait_body,
            &stmt->forever_body, &stmt->fork_branches, &stmt->then_branch,
            &stmt->else_branch,  &stmt->block,         &stmt->default_branch};
  }

  static void Assigns(Statement* stmt, std::vector<SequentialAssign*>* out) {
    if (stmt->kind == StatementKind::kAssign) {
      out->push_back(&stmt->assign);
    }
    for (auto* body : Bodies(stmt)) {
      for (auto& inner : *body) {
        Assigns(&inner, out);
      }
    }
  }

  static bool Matters(const Statement& stmt, const Expr& value,
                      const std::vector<SequentialAssign*>& assigns) {
    if (stmt.kind != StatementKind::kBlock || ExprHasSystemCall(value)) {
      return true;  // it waits, or asks something that may answer differently
    }
    if (assigns.front()->nonblocking) {
      return false;
    }
    if (assigns.front()->delay) {
      return true;
    }
    std::unordered_set<std::string> read;
    CollectIdentifiers(value, &read);
    for (const auto* assign : assigns) {
      if (read.count(assign->lhs) > 0) {
        return true;
      }
    }
    return false;
  }

  void Visit(std::vector<Statement>* statements) {
    for (auto& stmt : *statements) {
      if (stmt.holds_value) {
        stmt.holds_value = false;
        Hold(&stmt);
      }
      for (auto& item : stmt.case_items) {
        Visit(&item.body);
      }
      for (auto* body : Bodies(&stmt)) {
        Visit(body);
      }
    }
  }

  void Hold(Statement* stmt) {
    std::vector<SequentialAssign*> assigns;
    Assigns(stmt, &assigns);
    if (assigns.empty() || !assigns.front()->rhs) {
      return;
    }
    // The parts of a concatenation are slices of one value, as wide as all.
    Expr& first = *assigns.front()->rhs;
    const bool sliced = first.kind == ExprKind::kSelect && first.base &&
                        first.base->kind == ExprKind::kUnary &&
                        first.base->unary_op == 'K';
    const Expr& value = sliced ? *first.base->operand : first;
    if (!Matters(*stmt, value, assigns)) {
      return;
    }
    Net net;
    net.name = "__gpga_held" + std::to_string(nets_.size());
    net.type = NetType::kReg;
    if (sliced) {
      net.width = first.base->number_width;
    } else {
      const SequentialAssign& assign = *assigns.front();
      net.is_real = SignalIsReal(*flat_, assign.lhs);
      net.width = net.is_real ? 64 : SignalWidth(*flat_, assign.lhs);
    }
    Statement keep;
    keep.kind = StatementKind::kAssign;
    keep.assign.lhs = net.name;
    keep.assign.rhs = gpga::CloneExpr(value);
    keep.assign.nonblocking = false;
    if (stmt->kind == StatementKind::kBlock && assigns.front()->delay &&
        !assigns.front()->nonblocking) {
      keep.assign.delay = std::move(assigns.front()->delay);
      for (auto* assign : assigns) {
        assign->delay = nullptr;
      }
    }
    for (auto* assign : assigns) {
      if (sliced && assign->rhs->base) {
        assign->rhs->base = MakeIdentifierExpr(net.name);
      } else {
        assign->rhs = MakeIdentifierExpr(net.name);
      }
    }
    nets_.push_back(std::move(net));
    Statement both;
    both.kind = StatementKind::kBlock;
    both.block.push_back(std::move(keep));
    both.block.push_back(std::move(*stmt));
    *stmt = std::move(both);
  }

  Module* flat_;
  std::vector<Net> nets_;
};

/// "m[i][3:0] <= #2 a;": the queue of delayed values has one number for the
/// place, so that counts bits through the whole array. It holds 64 bits of a
/// value, so wider ones go in pieces.
class DelayedParts {
 public:
  explicit DelayedParts(Module* flat) : flat_(flat) {}

  void Run() {
    for (auto& block : flat_->always_blocks) {
      Visit(&block.statements);
    }
    for (auto& net : nets_) {
      flat_->nets.push_back(std::move(net));
    }
  }

 private:
  using ExprPtr = std::unique_ptr<Expr>;

  void Visit(std::vector<Statement>* statements) {
    for (auto& stmt : *statements) {
      for (auto* body :
           {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
            &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
            &stmt.forever_body, &stmt.fork_branches, &stmt.then_branch,
            &stmt.else_branch, &stmt.block, &stmt.default_branch}) {
        Visit(body);
      }
      for (auto& item : stmt.case_items) {
        Visit(&item.body);
      }
      if (stmt.kind == StatementKind::kAssign && stmt.assign.delay &&
          stmt.assign.nonblocking && stmt.assign.rhs) {
        Split(&stmt);
      }
    }
  }

  static ExprPtr Word(uint64_t value) { return MakeNumberExprWidth(value, 32); }
  static ExprPtr Unsigned(const Expr& value) {
    return MakeCastExpr(gpga::CloneExpr(value), 32, false);
  }

  /// A register of more than 64 bits.
  void SplitPlain(Statement* stmt) {
    SequentialAssign& assign = stmt->assign;
    if (assign.lhs_index) {
      return;
    }
    int width = SignalWidth(*flat_, assign.lhs);
    int low = 0;
    if (assign.lhs_indexed_range) {
      width = assign.lhs_indexed_width;
    } else if (assign.lhs_has_range) {
      width = std::abs(assign.lhs_msb - assign.lhs_lsb) + 1;
      low = std::min(assign.lhs_msb, assign.lhs_lsb);
    }
    if (width <= 64) {
      return;
    }
    std::vector<Statement> all;
    const std::string held = Hold(std::move(assign.rhs), width, &all);
    for (int from = 0; from < width; from += 64) {
      const int bits = std::min(64, width - from);
      Statement piece;
      piece.kind = StatementKind::kAssign;
      piece.assign.lhs = assign.lhs;
      piece.assign.nonblocking = true;
      piece.assign.is_inertial = assign.is_inertial;
      piece.assign.delay = gpga::CloneExpr(*assign.delay);
      piece.assign.lhs_has_range = true;
      if (assign.lhs_indexed_range) {
        piece.assign.lhs_indexed_range = true;
        piece.assign.lhs_indexed_width = bits;
        piece.assign.lhs_lsb_expr =
            MakeBinaryExpr('+', Unsigned(*assign.lhs_lsb_expr),
                           Word(static_cast<uint64_t>(from)));
      } else {
        piece.assign.lhs_msb = low + from + bits - 1;
        piece.assign.lhs_lsb = low + from;
      }
      piece.assign.rhs = Piece(held, from, bits);
      all.push_back(std::move(piece));
    }
    Statement block;
    block.kind = StatementKind::kBlock;
    block.block = std::move(all);
    *stmt = std::move(block);
  }

  std::string Hold(ExprPtr value, int width, std::vector<Statement>* out) {
    Net whole;
    whole.type = NetType::kReg;
    whole.name = "__gpga_held_late" + std::to_string(nets_.size());
    whole.width = width;
    const std::string name = whole.name;
    nets_.push_back(std::move(whole));
    Statement keep;
    keep.kind = StatementKind::kAssign;
    keep.assign.lhs = name;
    keep.assign.rhs = std::move(value);
    keep.assign.nonblocking = false;
    out->push_back(std::move(keep));
    return name;
  }

  static ExprPtr Piece(const std::string& held, int from, int bits) {
    auto piece =
        MakeRangeSelectExpr(MakeIdentifierExpr(held), from + bits - 1, from);
    piece->has_range = bits > 1;
    return piece;
  }

  void Split(Statement* stmt) {
    SequentialAssign& assign = stmt->assign;
    const Net* net = FindNet(*flat_, assign.lhs);
    if (!net || net->array_size <= 0) {
      if (!SignalIsReal(*flat_, assign.lhs)) {
        SplitPlain(stmt);
      }
      return;
    }
    if (net->is_real || !assign.lhs_index || !assign.lhs_indices.empty()) {
      return;
    }
    const int element = net->width;
    const bool part = assign.lhs_has_range || assign.lhs_indexed_range;
    if (!part && element <= 64) {
      return;
    }
    int width = element;
    ExprPtr low = Word(0);
    if (assign.lhs_indexed_range) {
      width = assign.lhs_indexed_width;
      if (!assign.lhs_lsb_expr) {
        return;
      }
      low = Unsigned(*assign.lhs_lsb_expr);
    } else if (assign.lhs_has_range) {
      width = std::abs(assign.lhs_msb - assign.lhs_lsb) + 1;
      low = Word(static_cast<uint64_t>(
          std::max(0, std::min(assign.lhs_msb, assign.lhs_lsb))));
    }
    if (width <= 0 || width > element) {
      return;
    }
    const ExprPtr index = Unsigned(*assign.lhs_index);
    const uint64_t size = static_cast<uint64_t>(net->array_size);
    auto place = [&](int offset) {
      auto here = MakeBinaryExpr(
          'A',
          MakeBinaryExpr('<', gpga::CloneExpr(*index), Word(size)),
          MakeBinaryExpr('L', gpga::CloneExpr(*low),
                         Word(static_cast<uint64_t>(element - width))));
      auto bit = MakeBinaryExpr(
          '+',
          MakeBinaryExpr('*', gpga::CloneExpr(*index),
                         Word(static_cast<uint64_t>(element))),
          MakeBinaryExpr('+', gpga::CloneExpr(*low),
                         Word(static_cast<uint64_t>(offset))));
      return MakeTernaryExpr(std::move(here), std::move(bit), Word(~0u));
    };
    std::vector<Statement> all;
    std::string held;
    if (width > 64) {
      held = Hold(std::move(assign.rhs), width, &all);
    }
    for (int from = 0; from < width; from += 64) {
      const int bits = std::min(64, width - from);
      Statement piece;
      piece.kind = StatementKind::kAssign;
      piece.assign.lhs = assign.lhs;
      piece.assign.nonblocking = true;
      piece.assign.is_inertial = assign.is_inertial;
      piece.assign.delay = gpga::CloneExpr(*assign.delay);
      piece.assign.lhs_index = place(from);
      piece.assign.lhs_part_width = bits;
      piece.assign.rhs = held.empty() ? std::move(assign.rhs)
                                      : Piece(held, from, bits);
      all.push_back(std::move(piece));
    }
    if (all.size() == 1) {
      *stmt = std::move(all.front());
      return;
    }
    Statement block;
    block.kind = StatementKind::kBlock;
    block.block = std::move(all);
    *stmt = std::move(block);
  }

  Module* flat_;
  std::vector<Net> nets_;
};

/// Gives every operator the width and sign that its context asks for (IEEE
/// 1364-2005, 5.4 and 5.5). The generators work an operator out at the width of
/// its widest operand; where the target of an assignment, the other side of a
/// comparison or an outer operator is wider, an operand is widened here, so
/// that no carry is lost. Also resolves the casts ('K') of inlined functions
/// and of concatenated targets; none are left afterwards.
class ContextSizer {
 public:
  ContextSizer(Module* module, bool four_state) : module_(module) {
    four_state_ = four_state;
    for (const auto& net : module->nets) {
      signals_[net.name] =
          Signal{net.width, net.is_signed, net.is_real,
                 net.array_size > 0 || !net.array_dims.empty()};
    }
    for (const auto& port : module->ports) {
      Signal& signal = signals_[port.name];
      signal.width = port.width;
      signal.is_signed = port.is_signed;
      signal.is_real = port.is_real;
    }
  }

  void Run() {
    for (auto& assign : module_->assigns) {
      const int width =
          assign.lhs_has_range
              ? std::abs(assign.lhs_msb - assign.lhs_lsb) + 1
              : Find(assign.lhs).width;
      if (Find(assign.lhs).is_real) {
        AsReal(&assign.rhs);
      } else {
        Size(&assign.rhs, width);
      }
    }
    for (auto& sw : module_->switches) {
      Size(&sw.control, 0);
      Size(&sw.control_n, 0);
    }
    for (auto& block : module_->always_blocks) {
      SizeStatements(&block.statements);
    }
    for (auto& task : module_->tasks) {
      const auto outer = signals_;
      for (const auto& arg : task.args) {
        signals_[arg.name] = Signal{arg.width, arg.is_signed, arg.is_real, false};
      }
      SizeStatements(&task.body);
      signals_ = outer;
    }
    for (auto& block : module_->always_blocks) {
      DropUnreadLoopExits(&block.statements);
    }
    for (auto& task : module_->tasks) {
      DropUnreadLoopExits(&task.body);
    }
    CutDeepOnes();
  }

 private:
  using Keep = std::function<std::string(std::unique_ptr<Expr>)>;

  /// Metal's compiler takes brackets that are 256 deep. An expression that goes
  /// deeper is worked out in pieces; every part has its width by now.
  static constexpr int kDeepest = 24;

  int Cut(std::unique_ptr<Expr>* slot, const Keep& keep) {
    if (!*slot) {
      return 0;
    }
    Expr& expr = **slot;
    int height = 0;
    for (auto* part :
         {&expr.operand, &expr.lhs, &expr.rhs, &expr.condition, &expr.then_expr,
          &expr.else_expr, &expr.index}) {
      height = std::max(height, Cut(part, keep));
    }
    if (expr.kind == ExprKind::kSelect || expr.kind == ExprKind::kIndex) {
      if (expr.base && expr.base->kind != ExprKind::kIdentifier &&
          expr.base->kind != ExprKind::kIndex) {
        height = std::max(height, Cut(&expr.base, keep));
      }
    }
    for (auto& element : expr.elements) {
      height = std::max(height, Cut(&element, keep));
    }
    for (auto& arg : expr.call_args) {
      height = std::max(height, Cut(&arg, keep));
    }
    if (++height < kDeepest || expr.kind == ExprKind::kNumber ||
        expr.kind == ExprKind::kString || expr.kind == ExprKind::kCall) {
      return height;
    }
    const std::string name = keep(std::move(*slot));
    *slot = MakeIdentifierExpr(name);
    return 1;
  }

  std::string AddPiece(const Expr& expr, NetType type) {
    Net net;
    net.type = type;
    net.name = "__gpga_held_piece" + std::to_string(pieces_.size());
    net.is_real = Real(expr);
    net.width = net.is_real ? 64 : std::max(Width(expr), 1);
    net.is_signed = net.is_real || Signed(expr);
    signals_[net.name] = Signal{net.width, net.is_signed, net.is_real, false};
    pieces_.push_back(net);
    return net.name;
  }

  void CutDeepOnes() {
    std::vector<Assign> more;
    const Keep as_wire = [&](std::unique_ptr<Expr> expr) {
      const std::string name = AddPiece(*expr, NetType::kWire);
      Assign assign;
      assign.lhs = name;
      assign.rhs = std::move(expr);
      assign.is_implicit = true;
      more.push_back(std::move(assign));
      return name;
    };
    for (auto& assign : module_->assigns) {
      Cut(&assign.rhs, as_wire);
    }
    for (auto& block : module_->always_blocks) {
      CutStatements(&block.statements, as_wire);
    }
    for (auto& assign : more) {
      module_->assigns.push_back(std::move(assign));
    }
    for (auto& net : pieces_) {
      module_->nets.push_back(std::move(net));
    }
  }

  void CutStatements(std::vector<Statement>* statements, const Keep& as_wire) {
    std::vector<Statement> out;
    for (auto& stmt : *statements) {
      std::vector<Statement> before;
      const Keep as_step = [&](std::unique_ptr<Expr> expr) {
        const std::string name = AddPiece(*expr, NetType::kReg);
        Statement step;
        step.kind = StatementKind::kAssign;
        step.assign.lhs = name;
        step.assign.rhs = std::move(expr);
        step.assign.nonblocking = false;
        before.push_back(std::move(step));
        return name;
      };
      const bool later =
          stmt.kind == StatementKind::kTaskCall &&
          (stmt.task_name.find("monitor") != std::string::npos ||
           stmt.task_name.find("strobe") != std::string::npos);
      for (auto& arg : stmt.task_args) {
        Cut(&arg, later ? as_wire : as_step);
      }
      for (auto* slot :
           {&stmt.assign.rhs, &stmt.assign.lhs_index, &stmt.assign.lhs_msb_expr,
            &stmt.assign.lhs_lsb_expr, &stmt.assign.delay, &stmt.condition,
            &stmt.case_expr, &stmt.repeat_count, &stmt.delay}) {
        Cut(slot, as_step);
      }
      for (auto& index : stmt.assign.lhs_indices) {
        Cut(&index, as_step);
      }
      Cut(&stmt.wait_condition, as_wire);
      Cut(&stmt.event_expr, as_wire);
      for (auto& item : stmt.event_items) {
        Cut(&item.expr, as_wire);
      }
      for (auto* body : Bodies(&stmt)) {
        if (body != &stmt.fork_branches) {
          CutStatements(body, as_wire);
          continue;
        }
        for (auto& branch : *body) {  // stays one statement
          std::vector<Statement> one;
          one.push_back(std::move(branch));
          CutStatements(&one, as_wire);
          if (one.size() == 1) {
            branch = std::move(one.front());
          } else {
            branch = Statement{};
            branch.kind = StatementKind::kBlock;
            branch.block = std::move(one);
          }
        }
      }
      for (auto& item : stmt.case_items) {
        for (auto& label : item.labels) {
          Cut(&label, as_step);
        }
        CutStatements(&item.body, as_wire);
      }
      if (stmt.while_condition) {  // worked out before every round
        const size_t from = before.size();
        Cut(&stmt.while_condition, as_step);
        for (size_t i = from; i < before.size(); ++i) {
          Statement again;
          again.kind = StatementKind::kAssign;
          again.assign.lhs = before[i].assign.lhs;
          again.assign.rhs = gpga::CloneExpr(*before[i].assign.rhs);
          again.assign.nonblocking = false;
          stmt.while_body.push_back(std::move(again));
        }
      }
      if (!before.empty()) {
        for (auto& step : before) {
          out.push_back(std::move(step));
        }
      }
      out.push_back(std::move(stmt));
    }
    *statements = std::move(out);
  }

  struct Signal {
    int width = 32;
    bool is_signed = false;
    bool is_real = false;
    bool is_array = false;
  };

  Signal Find(const std::string& name) const {
    auto it = signals_.find(name);
    return it == signals_.end() ? Signal{} : it->second;
  }

  static bool IsYesNo(char op) {
    return op != 0 && std::strchr("ENCcWwZX<>LGAO", op) != nullptr;
  }
  static bool IsShift(char op) { return op == 'l' || op == 'r' || op == 'R'; }

  /// An operator whose operands take the width of the context.
  static bool TakesContext(const Expr& expr) {
    switch (expr.kind) {
      case ExprKind::kUnary:
        return expr.operand && (expr.unary_op == '+' || expr.unary_op == '-' ||
                                expr.unary_op == '~');
      case ExprKind::kBinary:
        return expr.lhs && expr.rhs && !IsYesNo(expr.op);
      case ExprKind::kTernary:
        return expr.then_expr && expr.else_expr;
      default:
        return false;
    }
  }

  bool Real(const Expr& expr) const {
    if (expr.real_when_sized < 0) {
      expr.real_when_sized = WorkOutReal(expr) ? 1 : 0;
    }
    return expr.real_when_sized == 1;
  }

  bool WorkOutReal(const Expr& expr) const {
    switch (expr.kind) {
      case ExprKind::kIdentifier:
        return Find(expr.ident).is_real;
      case ExprKind::kNumber:
        return expr.is_real_literal;
      case ExprKind::kUnary:
        return (expr.unary_op == '+' || expr.unary_op == '-') &&
               expr.operand && Real(*expr.operand);
      case ExprKind::kBinary:
        return std::strchr("+-*/p", expr.op) != nullptr && expr.op != 0 &&
               ((expr.lhs && Real(*expr.lhs)) ||
                (expr.rhs && Real(*expr.rhs)));
      case ExprKind::kTernary:
        return (expr.then_expr && Real(*expr.then_expr)) ||
               (expr.else_expr && Real(*expr.else_expr));
      case ExprKind::kIndex: {
        const Expr* base = expr.base.get();
        while (base && base->kind == ExprKind::kIndex) {
          base = base->base.get();
        }
        if (!base || base->kind != ExprKind::kIdentifier) {
          return false;
        }
        const Signal signal = Find(base->ident);
        return signal.is_real && signal.is_array;
      }
      case ExprKind::kCall: {
return IsRealCall(expr.ident);
      }
      default:
        return false;
    }
  }

  int Width(const Expr& expr) const {
    switch (expr.kind) {
      case ExprKind::kIdentifier:
        return Find(expr.ident).width;
      case ExprKind::kUnary:
        if (expr.unary_op == 'K') {
          return expr.number_width;
        }
        if (expr.unary_op == 'C') {
          return 32;
        }
        if (std::strchr("!&|^B", expr.unary_op) != nullptr) {
          return 1;
        }
        return expr.operand ? Width(*expr.operand) : 32;
      case ExprKind::kBinary: {
        if (IsYesNo(expr.op)) {
          return 1;
        }
        const int lhs = expr.lhs ? Width(*expr.lhs) : 32;
        if (IsShift(expr.op) || expr.op == 'p') {
          return lhs;
        }
        return std::max(lhs, expr.rhs ? Width(*expr.rhs) : 32);
      }
      case ExprKind::kTernary:
        return std::max(expr.then_expr ? Width(*expr.then_expr) : 32,
                        expr.else_expr ? Width(*expr.else_expr) : 32);
      case ExprKind::kIndex: {
        const Expr* base = expr.base.get();
        while (base && base->kind == ExprKind::kIndex) {
          base = base->base.get();
        }
        if (base && base->kind == ExprKind::kIdentifier) {
          const Signal signal = Find(base->ident);
          if (signal.is_array && base == expr.base.get()) {
            return signal.width;
          }
        }
        return 1;
      }
      case ExprKind::kCall:
        if (expr.ident == "$stime") {
          return 32;
        }
        return ExprWidth(expr, *module_);
      case ExprKind::kConcat: {
        int total = 0;
        for (const auto& element : expr.elements) {
          total += Width(*element);
        }
        return total * std::max(0, expr.repeat);
      }
      default:
        return ExprWidth(expr, *module_);
    }
  }

  bool Signed(const Expr& expr) const {
    if (Real(expr)) {
      return true;
    }
    switch (expr.kind) {
      case ExprKind::kIdentifier:
        return Find(expr.ident).is_signed;
      case ExprKind::kNumber:
        return expr.is_signed || !expr.has_base;
      case ExprKind::kUnary:
        if (expr.unary_op == 'K') {
          return expr.is_signed;
        }
        if (expr.unary_op == 'S') {
          return true;
        }
        if (std::strchr("UC&|^!B", expr.unary_op) != nullptr) {
          return false;
        }
        return expr.operand && Signed(*expr.operand);
      case ExprKind::kBinary:
        if (IsYesNo(expr.op)) {
          return false;
        }
        if (IsShift(expr.op)) {
          return expr.lhs && Signed(*expr.lhs);
        }
        return expr.lhs && expr.rhs && Signed(*expr.lhs) && Signed(*expr.rhs);
      case ExprKind::kTernary:
        return expr.then_expr && expr.else_expr && Signed(*expr.then_expr) &&
               Signed(*expr.else_expr);
      case ExprKind::kCall: {
        if (expr.ident == "$rtoi" || expr.ident == "$random") {
          return true;
        }
        const Function* func = FindFunction(*module_, expr.ident);
        return func && func->is_signed;
      }
      case ExprKind::kIndex:
        return IsSignedElement(expr, *module_);
      default:
        return false;
    }
  }

  /// A leaf at `width` bits; copies of the top bit when `is_signed`.
  static void Widen(std::unique_ptr<Expr>* expr, int from, int width,
                    bool is_signed) {
    const int more = width - from;
    Expr& leaf = **expr;
    if (leaf.kind == ExprKind::kNumber && leaf.is_unsized && from >= 32 &&
        from <= 64 &&
        (((leaf.x_bits | leaf.z_bits) >> (from - 1)) & 1u) != 0u) {
      // 'hx and 'bz are as wide as whoever asks.
      const bool is_x = ((leaf.x_bits >> (from - 1)) & 1u) != 0u;
      const uint64_t fill =
          MaskForWidth64(std::min(width, 64)) & ~MaskForWidth64(from);
      (is_x ? leaf.x_bits : leaf.z_bits) |= fill;
      leaf.has_width = true;
      leaf.has_base = true;
      leaf.is_signed = is_signed;
      leaf.number_width = std::min(width, 64);
      if (width > 64) {
        auto bit = MakeNumberExprWidth(0u, 1);
        (is_x ? bit->x_bits : bit->z_bits) = 1u;
        bit->has_base = true;
        auto row = std::make_unique<Expr>();
        row->kind = ExprKind::kConcat;
        row->repeat = width - 64;
        row->elements.push_back(std::move(bit));
        auto all = std::make_unique<Expr>();
        all->kind = ExprKind::kConcat;
        all->elements.push_back(std::move(row));
        all->elements.push_back(std::move(*expr));
        *expr = std::move(all);
      }
      return;
    }
    if (leaf.kind == ExprKind::kNumber && from <= 64 &&
        (!is_signed ||
         (((leaf.value_bits | leaf.x_bits | leaf.z_bits) >> (from - 1)) & 1u) ==
             0u ||
         (width <= 64 && leaf.x_bits == 0 && leaf.z_bits == 0))) {
      const uint64_t top = is_signed ? (leaf.value_bits >> (from - 1)) & 1u : 0u;
      if (top != 0u && from < 64) {
        const uint64_t fill = MaskForWidth64(width) & ~MaskForWidth64(from);
        leaf.value_bits |= fill;
        leaf.number |= fill;
      }
      leaf.has_width = true;
      leaf.number_width = width;
      if (!is_signed) {
        leaf.is_signed = false;
        leaf.has_base = true;
      }
      return;
    }
    auto wide = std::make_unique<Expr>();
    wide->kind = ExprKind::kConcat;
    if (is_signed && four_state_) {
      // The top bit as it is: 0, 1, x or z.
      auto copies = std::make_unique<Expr>();
      copies->kind = ExprKind::kConcat;
      copies->repeat = more;
      copies->elements.push_back(Low(gpga::CloneExpr(leaf), from - 1, from - 1));
      wide->elements.push_back(std::move(copies));
      wide->elements.push_back(std::move(*expr));
      *expr = MakeUnaryExpr('S', std::move(wide));
      return;
    }
    if (!is_signed) {
      wide->elements.push_back(MakeNumberExprWidth(0u, more));
      wide->elements.push_back(std::move(*expr));
      *expr = std::move(wide);
      return;
    }
    wide->elements.push_back(MakeTernaryExpr(
        Low(gpga::CloneExpr(leaf), from - 1, from - 1),
        MakeUnaryExpr('~', MakeNumberExprWidth(0u, more)),
        MakeNumberExprWidth(0u, more)));
    wide->elements.push_back(std::move(*expr));
    *expr = MakeUnaryExpr('S', std::move(wide));
  }

  /// value[msb:lsb]
  static std::unique_ptr<Expr> Low(std::unique_ptr<Expr> value, int msb,
                                   int lsb) {
    auto bits = std::make_unique<Expr>();
    bits->kind = ExprKind::kSelect;
    bits->has_range = true;
    bits->msb = msb;
    bits->lsb = lsb;
    bits->msb_expr = MakeNumberExpr(static_cast<uint64_t>(msb));
    bits->lsb_expr = MakeNumberExpr(static_cast<uint64_t>(lsb));
    bits->base = std::move(value);
    return bits;
  }

  /// An operand of an operator that works at `width` bits.
  void Operand(std::unique_ptr<Expr>* expr, int width, bool is_signed,
               bool drop_sign) {
    if (!*expr) {
      return;
    }
    if (TakesContext(**expr)) {
      Push(expr, width, is_signed);
      return;
    }
    Inside(expr);
    if ((*expr)->kind == ExprKind::kNumber && !Signed(**expr) &&
        Width(**expr) < width && (width <= 64 || (*expr)->is_unsized)) {
      Widen(expr, Width(**expr), width, false);  // 'hx fills up with x
      return;
    }
    // The generators fill up with zeros by themselves.
    if ((*expr)->kind == ExprKind::kString || !Signed(**expr)) {
      return;
    }
    const int from = Width(**expr);
    if (from < width) {
      Widen(expr, from, width, is_signed);
    } else if (drop_sign) {
      *expr = MakeUnaryExpr('U', std::move(*expr));
    }
  }

  void Push(std::unique_ptr<Expr>* expr, int width, bool is_signed) {
    Expr& node = **expr;
    const bool drop_sign = !is_signed && Signed(node);
    if (node.kind == ExprKind::kBinary && node.op == 'p' &&
        !Signed(*node.lhs) && Signed(*node.rhs)) {
      // The base has no sign, the exponent has one of its own.
      auto base = [&] { return gpga::CloneExpr(*node.lhs); };
      const int bits = std::max(Width(*node.lhs), 1);
      auto constant = [&](uint64_t value) {
        return MakeNumberExprWidth(value, std::min(bits, 64));
      };
      auto below = MakeBinaryExpr('<', gpga::CloneExpr(*node.rhs),
                                  MakeNumberExprSignedWidth(0, 32));
      auto inverse = MakeTernaryExpr(
          MakeBinaryExpr('E', base(), constant(1)), constant(1),
          MakeTernaryExpr(MakeBinaryExpr('E', base(), constant(0)),
                          MakeAllXExpr(bits), constant(0)));
      auto usual = MakeBinaryExpr('p', std::move(node.lhs),
                                  MakeUnaryExpr('U', std::move(node.rhs)));
      node.kind = ExprKind::kTernary;
      node.op = 0;
      node.condition = std::move(below);
      node.then_expr = std::move(inverse);
      node.else_expr = std::move(usual);
    }
    std::vector<std::unique_ptr<Expr>*> operands;
    if (node.kind == ExprKind::kUnary) {
      operands = {&node.operand};
    } else if (node.kind == ExprKind::kTernary) {
      Size(&node.condition, 0);
      operands = {&node.then_expr, &node.else_expr};
    } else if (IsShift(node.op) || node.op == 'p') {
      operands = {&node.lhs};
      if (IsShift(node.op) && Width(*node.rhs) > 64) {
        // Whoever shifts by more than 32 bits can say shifts everything out.
        auto most = [] {
          auto number = MakeNumberExpr(0xFFFFFFFFull);
          number->value_bits = number->number;
          number->number_width = 32;
          number->has_width = true;
          return number;
        };
        auto more = MakeBinaryExpr('>', gpga::CloneExpr(*node.rhs), most());
        node.rhs = MakeTernaryExpr(std::move(more), most(),
                                   MakeCastExpr(std::move(node.rhs), 32, false));
      }
      Size(&node.rhs, 0);
    } else {
      operands = {&node.lhs, &node.rhs};
    }
    for (auto* operand : operands) {
      Operand(operand, width, is_signed, drop_sign);
    }
    if (Width(node) >= width) {
      return;
    }
    // Only leaves are left: one at full width widens the operator. A literal
    // costs nothing.
    std::unique_ptr<Expr>* chosen = nullptr;
    for (auto* operand : operands) {
      if ((*operand)->kind != ExprKind::kString &&
          (!chosen || (*operand)->kind == ExprKind::kNumber)) {
        chosen = operand;
      }
    }
    if (chosen) {
      Widen(chosen, Width(**chosen), width, is_signed);
    }
  }

  /// `width`: what the target of the assignment asks for, 0: nothing does.
  void Size(std::unique_ptr<Expr>* expr, int width) {
    if (!*expr) {
      return;
    }
    if (Real(**expr)) {
      Inside(expr);
      if (width > 0) {
        Round(expr);
        ToInteger(expr, width);
      }
      return;
    }
    if (!TakesContext(**expr)) {
      Operand(expr, width, true, false);
      return;
    }
    Push(expr, std::max(Width(**expr), width), Signed(**expr));
  }

  /// Real to integer: the nearest one, halves away from zero. The generators
  /// cut off, so just less than a half is added first.
  static void Round(std::unique_ptr<Expr>* expr) {
    Expr& value = **expr;
    double half = std::nextafter(0.5, 0.0);
    if (value.kind == ExprKind::kNumber) {
      double number = 0.0;
      std::memcpy(&number, &value.value_bits, sizeof(number));
      number = std::trunc(number < 0.0 ? number - half : number + half);
      std::memcpy(&value.value_bits, &number, sizeof(number));
      return;
    }
    auto real = [](double number) {
      auto literal = std::make_unique<Expr>();
      literal->kind = ExprKind::kNumber;
      literal->is_real_literal = true;
      std::memcpy(&literal->value_bits, &number, sizeof(number));
      literal->number = literal->value_bits;
      return literal;
    };
    auto up = MakeBinaryExpr('+', gpga::CloneExpr(value), real(half));
    auto down = MakeBinaryExpr('-', gpga::CloneExpr(value), real(half));
    *expr = MakeTernaryExpr(MakeBinaryExpr('<', std::move(*expr), real(0.0)),
                            std::move(down), std::move(up));
  }

  /// $rtoi gives the lower 32 bits; the upper ones are asked for on their own.
  static void ToInteger(std::unique_ptr<Expr>* expr, int width) {
    auto call = [](const char* name, std::unique_ptr<Expr> arg) {
      auto out = std::make_unique<Expr>();
      out->kind = ExprKind::kCall;
      out->ident = name;
      out->call_args.push_back(std::move(arg));
      return out;
    };
    if (width <= 32) {
      *expr = MakeUnaryExpr('S', call("$rtoi", std::move(*expr)));
      return;
    }
    if (width > 64) {
      // Each 32 bits: floor(v / 2^low) without what lies above them.
      auto all = std::make_unique<Expr>();
      all->kind = ExprKind::kConcat;
      auto from = [&](int low) {
        return call("$floor",
                    MakeBinaryExpr('/', gpga::CloneExpr(**expr),
                                   MakeRealExpr(std::ldexp(1.0, low))));
      };
      for (int low = ((width - 1) / 32) * 32; low >= 0; low -= 32) {
        auto piece = call(
            "$rtoi",
            MakeBinaryExpr('-', from(low),
                           MakeBinaryExpr('*', from(low + 32),
                                          MakeRealExpr(4294967296.0))));
        const int bits = std::min(32, width - low);
        all->elements.push_back(bits == 32 ? std::move(piece)
                                           : Low(std::move(piece), bits - 1, 0));
      }
      *expr = MakeUnaryExpr('S', std::move(all));
      return;
    }
    auto step = std::make_unique<Expr>();
    step->kind = ExprKind::kNumber;
    step->is_real_literal = true;
    const double two_to_32 = 4294967296.0;
    std::memcpy(&step->value_bits, &two_to_32, sizeof(two_to_32));
    step->number = step->value_bits;
    auto both = std::make_unique<Expr>();
    both->kind = ExprKind::kConcat;
    both->elements.push_back(call(
        "$rtoi", call("$floor", MakeBinaryExpr('/', gpga::CloneExpr(**expr),
                                               std::move(step)))));
    both->elements.push_back(call("$rtoi", std::move(*expr)));
    *expr = MakeUnaryExpr('S', std::move(both));
  }

  /// More than 64 bits: piece by piece, each times its power of two.
  void WideAsReal(std::unique_ptr<Expr>* expr) {
    const int width = Width(**expr);
    auto sum = [&](const Expr& value) {
      std::unique_ptr<Expr> all;
      for (int low = 0; low < width; low += 64) {
        const int high = std::min(low + 63, width - 1);
        auto piece = MakeRangeSelectExpr(
            MakeCastExpr(gpga::CloneExpr(value), width, false), high, low);
        piece->has_range = high > low;
        auto part = MakeBinaryExpr('*', std::move(piece),
                                   MakeRealExpr(std::ldexp(1.0, low)));
        all = all ? MakeBinaryExpr('+', std::move(part), std::move(all))
                  : std::move(part);
      }
      return all;
    };
    if (!Signed(**expr)) {
      *expr = sum(**expr);
      return;
    }
    auto sign = MakeRangeSelectExpr(
        MakeCastExpr(gpga::CloneExpr(**expr), width, false), width - 1,
        width - 1);
    sign->has_range = false;
    auto minus = MakeUnaryExpr('-', gpga::CloneExpr(**expr));
    *expr = MakeTernaryExpr(std::move(sign),
                            MakeUnaryExpr('-', sum(*minus)), sum(**expr));
  }

  /// A value that a real operator or variable takes.
  void AsReal(std::unique_ptr<Expr>* expr) {
    if (!*expr) {
      return;
    }
    if (!Real(**expr) && Width(**expr) > 64) {
      WideAsReal(expr);
      Size(expr, 0);
      return;
    }
    if (Real(**expr) || !Signed(**expr)) {
      Size(expr, 0);
      return;
    }
    // With all its sign bits, so that it can be converted as it is.
    const int width = Width(**expr) <= 32 ? 32 : 64;
    Size(expr, width);
    if (!(**expr).has_width || (**expr).kind != ExprKind::kNumber) {
      *expr = MakeUnaryExpr('S', std::move(*expr));
    }
  }

  /// A negative index must stay one, not become a small positive one.
  void SizeIndex(std::unique_ptr<Expr>* expr) {
    if (*expr) {
      Size(expr, Signed(**expr) && (*expr)->kind != ExprKind::kNumber ? 32 : 0);
    }
  }

  void Compare(const std::vector<std::unique_ptr<Expr>*>& sides) {
    int width = 0;
    bool is_signed = true;
    bool real = false;
    for (auto* side : sides) {
      if (*side) {
        width = std::max(width, Width(**side));
        is_signed = is_signed && Signed(**side);
        real = real || Real(**side);
      }
    }
    for (auto* side : sides) {
      if (real) {
        AsReal(side);
      } else {
        Operand(side, width, is_signed, false);
      }
    }
  }

  /// What lies inside an expression that does not take the context's width.
  void Inside(std::unique_ptr<Expr>* expr) {
    Expr& node = **expr;
    switch (node.kind) {
      case ExprKind::kIdentifier:
        read_.insert(node.ident);
        return;
      case ExprKind::kUnary:
        if (node.unary_op == 'K') {
          Cast(expr);
          return;
        }
        Size(&node.operand, 0);
        return;
      case ExprKind::kBinary:
        if (Real(node)) {
          AsReal(&node.lhs);
          AsReal(&node.rhs);
          return;
        }
        if (IsYesNo(node.op) && node.op != 'A' && node.op != 'O') {
          Compare({&node.lhs, &node.rhs});
          return;
        }
        Size(&node.lhs, 0);
        Size(&node.rhs, 0);
        return;
      case ExprKind::kTernary:
        Size(&node.condition, 0);
        if (Real(node)) {
          for (auto* side : {&node.then_expr, &node.else_expr}) {
            AsReal(side);
            if (*side && !Real(**side)) {
              auto real = std::make_unique<Expr>();
              real->kind = ExprKind::kCall;
              real->ident = "$itor";
              real->call_args.push_back(std::move(*side));
              *side = std::move(real);
            }
          }
          return;
        }
        Size(&node.then_expr, 0);
        Size(&node.else_expr, 0);
        return;
      case ExprKind::kSelect:
      case ExprKind::kIndex:
        Size(&node.base, 0);
        SizeIndex(&node.index);
        SizeIndex(&node.msb_expr);
        SizeIndex(&node.lsb_expr);
        return;
      case ExprKind::kConcat:
        for (auto& element : node.elements) {
          Size(&element, 0);
        }
        return;
      case ExprKind::kCall:
        for (auto& arg : node.call_args) {
          if (Real(node) && node.ident != "$bitstoreal") {
            AsReal(&arg);
          } else {
            Size(&arg, 0);
          }
        }
        if (node.ident == "$rtoi") {
          *expr = MakeUnaryExpr('S', std::move(*expr));
        }
        return;
      default:
        return;
    }
  }

  void Cast(std::unique_ptr<Expr>* expr) {
    const int width = (*expr)->number_width;
    const bool is_signed = (*expr)->is_signed;
    std::unique_ptr<Expr> value = std::move((*expr)->operand);
    Size(&value, width);
    if (!Real(*value)) {
      const int from = Width(*value);
      if (from < width && value->kind != ExprKind::kString) {
        Widen(&value, from, width, Signed(*value));
      } else if (from > width) {
        value = Low(std::move(value), width - 1, 0);
      }
      if (Signed(*value) != is_signed) {
        value = MakeUnaryExpr(is_signed ? 'S' : 'U', std::move(value));
      }
    }
    *expr = std::move(value);
  }

  void SizeAssign(SequentialAssign* assign) {
    const Signal target = Find(assign->lhs);
    int width = target.width;
    if (assign->lhs_part_width > 0) {
      width = assign->lhs_part_width;
    } else if (assign->lhs_indexed_range) {
      width = assign->lhs_indexed_width;
    } else if (assign->lhs_has_range) {
      width = std::abs(assign->lhs_msb - assign->lhs_lsb) + 1;
    } else if (assign->lhs_index && !target.is_array) {
      width = 1;
    }
    if (target.is_real) {
      AsReal(&assign->rhs);
    } else {
      Size(&assign->rhs, width);
    }
    SizeIndex(&assign->lhs_index);
    for (auto& index : assign->lhs_indices) {
      SizeIndex(&index);
    }
    SizeIndex(&assign->lhs_msb_expr);
    SizeIndex(&assign->lhs_lsb_expr);
    Size(&assign->delay, 0);
  }

  /// An unrolled loop leaves its variable behind; mostly nobody asks for it.
  void DropUnreadLoopExits(std::vector<Statement>* statements) {
    statements->erase(
        std::remove_if(statements->begin(), statements->end(),
                       [&](const Statement& stmt) {
                         return stmt.kind == StatementKind::kAssign &&
                                stmt.assign.is_loop_exit &&
                                read_.count(stmt.assign.lhs) == 0;
                       }),
        statements->end());
    for (auto& stmt : *statements) {
      for (auto& item : stmt.case_items) {
        DropUnreadLoopExits(&item.body);
      }
      for (auto* body : Bodies(&stmt)) {
        DropUnreadLoopExits(body);
      }
    }
  }

  static std::vector<std::vector<Statement>*> Bodies(Statement* stmt) {
    return {&stmt->for_body,      &stmt->while_body,  &stmt->repeat_body,
            &stmt->delay_body,    &stmt->event_body,  &stmt->wait_body,
            &stmt->forever_body,  &stmt->fork_branches, &stmt->then_branch,
            &stmt->else_branch,   &stmt->block,       &stmt->default_branch};
  }

  void SizeStatements(std::vector<Statement>* statements) {
    for (auto& stmt : *statements) {
      SizeStatement(&stmt);
    }
  }

  /// posedge and negedge of a vector are those of its lowest bit.
  void SizeEvent(std::unique_ptr<Expr>* expr, EventEdgeKind edge) {
    Size(expr, 0);
    if (*expr && edge != EventEdgeKind::kAny && !Real(**expr) &&
        Width(**expr) > 1) {
      *expr = Low(std::move(*expr), 0, 0);
    }
  }

  /// "case (r) 1: a; 2.5: b;" with a real number somewhere: as a row of ifs.
  void RealCase(Statement* stmt) {
    if (stmt->kind != StatementKind::kCase || !stmt->case_expr) {
      return;
    }
    bool real = Real(*stmt->case_expr);
    for (const auto& item : stmt->case_items) {
      for (const auto& label : item.labels) {
        real = real || (label && Real(*label));
      }
    }
    if (!real) {
      return;
    }
    std::vector<Statement> rest = std::move(stmt->default_branch);
    for (size_t i = stmt->case_items.size(); i-- > 0;) {
      CaseItem& item = stmt->case_items[i];
      std::unique_ptr<Expr> any;
      for (auto& label : item.labels) {
        auto same = MakeBinaryExpr('E', gpga::CloneExpr(*stmt->case_expr),
                                   std::move(label));
        any = any ? MakeBinaryExpr('O', std::move(any), std::move(same))
                  : std::move(same);
      }
      if (!any) {
        continue;
      }
      Statement choose;
      choose.kind = StatementKind::kIf;
      choose.condition = std::move(any);
      choose.then_branch = std::move(item.body);
      choose.else_branch = std::move(rest);
      rest.clear();
      rest.push_back(std::move(choose));
    }
    Statement block;
    block.kind = StatementKind::kBlock;
    block.block = std::move(rest);
    *stmt = std::move(block);
  }

  void SizeStatement(Statement* stmt) {
    RealCase(stmt);
    SizeAssign(&stmt->assign);
    Size(&stmt->for_init_rhs, Find(stmt->for_init_lhs).width);
    Size(&stmt->for_condition, 0);
    Size(&stmt->for_step_rhs, Find(stmt->for_step_lhs).width);
    Size(&stmt->while_condition, 0);
    Size(&stmt->repeat_count, 0);
    Size(&stmt->delay, 0);
    SizeEvent(&stmt->event_expr, stmt->event_edge);
    for (auto& item : stmt->event_items) {
      SizeEvent(&item.expr, item.edge);
    }
    Size(&stmt->wait_condition, 0);
    Size(&stmt->condition, 0);
    const Task* task = nullptr;
    for (const auto& candidate : module_->tasks) {
      if (stmt->kind == StatementKind::kTaskCall &&
          candidate.name == stmt->task_name) {
        task = &candidate;
      }
    }
    for (size_t i = 0; i < stmt->task_args.size(); ++i) {
      const bool sized = task && i < task->args.size() && !task->args[i].is_real;
      Size(&stmt->task_args[i], sized ? task->args[i].width : 0);
    }
    if (stmt->case_expr) {
      std::vector<std::unique_ptr<Expr>*> sides = {&stmt->case_expr};
      for (auto& item : stmt->case_items) {
        for (auto& label : item.labels) {
          sides.push_back(&label);
        }
      }
      Compare(sides);
    }
    for (auto& item : stmt->case_items) {
      SizeStatements(&item.body);
    }
    for (auto* body : Bodies(stmt)) {
      SizeStatements(body);
    }
  }

  Module* module_;
  static inline bool four_state_ = false;
  std::vector<Net> pieces_;
  std::unordered_map<std::string, Signal> signals_;
  std::unordered_set<std::string> read_;
};

}  // namespace

namespace {

/// A constant as text, to tell whether two instances want the same.
void Spell(const Expr& expr, std::string* out) {
  *out += "(" + std::to_string(static_cast<int>(expr.kind)) + expr.op +
          expr.unary_op + expr.ident + "'" + expr.string_value + "'" +
          std::to_string(expr.number) + "," + std::to_string(expr.value_bits) +
          "," + std::to_string(expr.x_bits) + "," +
          std::to_string(expr.z_bits) + "," +
          std::to_string(expr.has_width ? expr.number_width : 0) +
          (expr.is_signed ? "s" : "") + (expr.is_real_literal ? "r" : "");
  for (const auto* part :
       {&expr.operand, &expr.lhs, &expr.rhs, &expr.condition, &expr.then_expr,
        &expr.else_expr, &expr.base, &expr.index, &expr.msb_expr,
        &expr.lsb_expr, &expr.repeat_expr}) {
    if (*part) {
      Spell(**part, out);
    } else {
      *out += "-";
    }
  }
  for (const auto& element : expr.elements) {
    Spell(*element, out);
  }
  for (const auto& arg : expr.call_args) {
    Spell(*arg, out);
  }
  *out += ")";
}

}  // namespace

bool SpecializeModules(Program* program, Diagnostics* diagnostics) {
  std::unordered_map<std::string, size_t> by_name;
  for (size_t i = 0; i < program->modules.size(); ++i) {
    by_name.emplace(program->modules[i].name, i);
  }
  std::unordered_map<std::string, std::string> made;  // key -> module
  // New modules join at the end and get their turn like the others.
  for (size_t m = 0; m < program->modules.size(); ++m) {
    Diagnostics scratch;
    ParamBindings own;
    if (program->modules[m].instances.empty() ||
        !BuildParamBindings(program->modules[m], nullptr, nullptr, &own,
                            &scratch)) {
      continue;  // elaboration has the words for it
    }
    std::vector<DefParam> defparams = std::move(program->modules[m].defparams);
    program->modules[m].defparams.clear();
    std::unordered_set<size_t> used;
    const std::string self = program->modules[m].name + ".";
    for (size_t i = 0; i < program->modules[m].instances.size(); ++i) {
      Instance instance = CloneInstance(program->modules[m].instances[i]);
      std::vector<DefParam> below;
      for (size_t d = 0; d < defparams.size(); ++d) {
        DefParam& defparam = defparams[d];
        if (defparam.instance.compare(0, self.size(), self) == 0) {
          defparam.instance.erase(0, self.size());  // "defparam top.u.W = 3;"
        }
        if (MatchDefparamInstance(defparam.instance, instance.name, nullptr)) {
          used.insert(d);
        }
      }
      if (!ApplyDefparamsToInstance(defparams, instance, &instance, &below,
                                    diagnostics)) {
        return false;
      }
      auto child_at = by_name.find(instance.module_name);
      if (child_at == by_name.end() ||
          (instance.param_overrides.empty() && below.empty())) {
        continue;
      }
      const size_t c = child_at->second;
      for (auto& defparam : below) {
        if (defparam.expr) {
          defparam.expr = CloneExprWithParams(
              *defparam.expr, [](const std::string& ident) { return ident; },
              own, &program->modules[m], diagnostics, nullptr);
          if (!defparam.expr) {
            return false;
          }
        }
      }
      ParamBindings wanted;
      if (!BuildParamBindings(program->modules[c], &instance, &own, &wanted,
                              diagnostics)) {
        return false;
      }
      std::unordered_map<std::string, std::shared_ptr<Expr>> values;
      std::string key = instance.module_name;
      std::string words;
      for (const auto& param : program->modules[c].parameters) {
        if (param.is_local) {
          continue;
        }
        std::unique_ptr<Expr> value =
            gpga::CloneExpr(*wanted.exprs.at(param.name));
        auto known = wanted.values.find(param.name);
        if (known != wanted.values.end() && value->kind == ExprKind::kNumber &&
            value->is_signed && known->second < 0) {
          // The parser reads a literal as it stands, without its sign.
          value = MakeUnaryExpr(
              '-', MakeNumberExprSignedWidth(
                       -known->second,
                       value->has_width ? value->number_width : 32));
        }
        key += "|" + param.name + "=";
        Spell(*value, &key);
        words += (words.empty() ? "" : ", ") + param.name;
        if (known != wanted.values.end()) {
          words += "=" + std::to_string(known->second);
        }
        values[param.name] = std::move(value);
      }
      for (const auto& defparam : below) {
        key += "|" + defparam.instance + "." + defparam.param + "=";
        if (defparam.expr) {
          Spell(*defparam.expr, &key);
        }
      }
      auto known = made.find(key);
      if (known == made.end()) {
        Module special;
        if (program->modules[c].parse_again) {
          const auto parse_again = program->modules[c].parse_again;
          if (!parse_again(values, &special)) {
            return false;
          }
        } else {
          continue;  // no parameters and nothing to parse
        }
        special.name = instance.module_name + "(" + words + ")";
        while (by_name.count(special.name) > 0) {
          special.name += "'";
        }
        special.is_instantiated = true;
        for (auto& defparam : below) {
          special.defparams.push_back(std::move(defparam));
        }
        known = made.emplace(key, special.name).first;
        by_name[special.name] = program->modules.size();
        program->modules.push_back(std::move(special));
      }
      program->modules[c].is_instantiated = true;
      instance.module_name = known->second;
      instance.param_overrides.clear();
      program->modules[m].instances[i] = std::move(instance);
    }
    for (size_t d = 0; d < defparams.size(); ++d) {
      if (used.count(d) == 0) {
        program->modules[m].defparams.push_back(std::move(defparams[d]));
      }
    }
  }
  return true;
}

bool Elaborate(const Program& program, ElaboratedDesign* out_design,
               Diagnostics* diagnostics, bool enable_4state,
               bool verbose_warnings) {
  if (!out_design || !diagnostics) {
    return false;
  }
  if (program.modules.empty()) {
    diagnostics->Add(Severity::kError, "no modules to elaborate");
    return false;
  }

  if (!ValidateDefparamsForProgram(program, diagnostics)) {
    return false;
  }

  std::string top_name;
  if (!FindTopModule(program, &top_name, diagnostics)) {
    return false;
  }
  return Elaborate(program, top_name, out_design, diagnostics, enable_4state,
                   verbose_warnings);
}

bool Elaborate(const Program& program, const std::string& top_name,
               ElaboratedDesign* out_design, Diagnostics* diagnostics,
               bool enable_4state, bool verbose_warnings) {
  if (!out_design || !diagnostics) {
    return false;
  }
  if (program.modules.empty()) {
    diagnostics->Add(Severity::kError, "no modules to elaborate");
    return false;
  }

  if (!ValidateDefparamsForProgram(program, diagnostics)) {
    return false;
  }

  const Module* top = FindModule(program, top_name);
  if (!top) {
    diagnostics->Add(Severity::kError,
                     "top module '" + top_name + "' not found");
    return false;
  }

  Module flat;
  g_tick = ParseTimeScale(top->timescale).precision;
  std::unordered_set<std::string> timed;
  FindTick(program, *top, &timed, &g_tick);
  flat.timescale = TimeScaleName(g_tick);
  ParamBindings top_params;
  if (!BuildParamBindings(*top, nullptr, nullptr, &top_params, diagnostics)) {
    return false;
  }
  std::unordered_map<std::string, PortBinding> port_map;
  std::unordered_set<std::string> stack;
  std::unordered_set<std::string> net_names;
  std::unordered_map<std::string, std::string> flat_to_hier;
  if (!InlineModule(program, *top, "", top->name, top_params, port_map, &flat,
                    diagnostics, &stack, &net_names, &flat_to_hier,
                    enable_4state, nullptr)) {
    return false;
  }

  AlwaysBlock seeds;
  seeds.edge = EdgeKind::kInitial;
  seeds.is_decl_init = true;
  for (const auto& net : flat.nets) {
    if (net.name == kRandomSeed || net.name == kUrandomSeed) {
      Statement zero;
      zero.kind = StatementKind::kAssign;
      zero.assign.lhs = net.name;
      zero.assign.rhs = MakeNumberExprWidth(0u, 32);
      zero.assign.nonblocking = false;
      seeds.statements.push_back(std::move(zero));
    }
  }
  if (!seeds.statements.empty()) {
    flat.always_blocks.insert(flat.always_blocks.begin(), std::move(seeds));
  }

  // The scheduler keeps its notes on an array in two words, and the VM takes a
  // size of one for a plain variable: an array of one gets a spare element.
  for (auto& net : flat.nets) {
    if (net.array_size == 1) {
      net.array_size = 2;
      if (net.array_dims.size() == 1) {
        net.array_dims.front().size = 2;
      }
    }
  }
  for (auto& block : flat.always_blocks) {
    LowerDisplayRadix(&block.statements);
  }
  for (auto& task : flat.tasks) {
    LowerDisplayRadix(&task.body);
  }
  if (!ValidateSwitches(flat, diagnostics)) {
    return false;
  }
  SplitWireArrays(&flat, enable_4state);
  JoinSwitchedNets(&flat);
  ForceWires(&flat);
  PathDelays(&flat, enable_4state).Run();
  if (enable_4state) {
    WidenPartialDrivers(&flat);
  }
  DelayLowering(&flat).Run();
  HeldValues(&flat).Run();

  if (!ValidateSingleDrivers(flat, diagnostics, true)) {
    return false;
  }
  if (!ValidateNoFunctionCalls(flat, diagnostics)) {
    return false;
  }
  for (const auto& assign : flat.assigns) {
    if (assign.rhs) {
      std::string name;
      if (ExprFindIoCall(*assign.rhs, &name)) {
        diagnostics->Add(
            Severity::kError,
            "file I/O system function '" + name +
                "' not supported in continuous assignments");
        return false;
      }
    }
  }
  HoistPlusargsCalls(&flat);
  for (const auto& block : flat.always_blocks) {
    for (const auto& stmt : block.statements) {
      if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
        return false;
      }
    }
  }
  for (const auto& task : flat.tasks) {
    for (const auto& stmt : task.body) {
      if (!ValidateIoSystemFunctionUse(stmt, diagnostics)) {
        return false;
      }
    }
  }
  if (!ValidateCombinationalAcyclic(flat, diagnostics)) {
    return false;
  }
  if (!ValidateModuleIdentifiers(flat, diagnostics)) {
    return false;
  }
  WarnUndeclaredClocks(flat, diagnostics);
  WarnNonblockingInCombAlways(flat, diagnostics);
  if (verbose_warnings) {
    WarnUndrivenWires(flat, diagnostics, enable_4state);
  }
  AlwaysAsLoops(&flat);
  OutOfRange(&flat).Run();
  PartsOverTheEdge(&flat).Run();
  if (enable_4state) {
    FloatUndrivenBits(&flat);
  }
  DelayedParts(&flat).Run();
  ContextSizer(&flat, enable_4state).Run();
  g_expressions_are_sized = true;

  out_design->top = std::move(flat);
  out_design->flat_to_hier = std::move(flat_to_hier);
  return true;
}

}  // namespace gpga
