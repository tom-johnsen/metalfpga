#include "core/lowering.hh"

#include <algorithm>
#include <functional>
#include <iterator>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gpga {

namespace {

using ExprPtr = std::unique_ptr<Expr>;
using Names = std::unordered_map<std::string, std::string>;
using Values = std::unordered_map<std::string, int64_t>;

// ---------------------------------------------------------------------------
// Small pieces of syntax tree

ExprPtr Name(const std::string& name) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kIdentifier;
  expr->ident = name;
  return expr;
}

ExprPtr Number(int64_t value) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kNumber;
  const uint64_t bits = static_cast<uint64_t>(value) & 0xFFFFFFFFull;
  expr->number = bits;
  expr->value_bits = bits;
  expr->number_width = 32;
  expr->has_width = true;
  expr->is_signed = true;
  return expr;
}

/// x in every bit of whatever it is assigned to; 0 without --4state.
ExprPtr Unknown() {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kUnary;
  expr->unary_op = 'S';
  auto bit = std::make_unique<Expr>();
  bit->kind = ExprKind::kNumber;
  bit->x_bits = 1;
  bit->number_width = 1;
  bit->has_width = true;
  bit->has_base = true;
  bit->base_char = 'b';
  bit->is_signed = true;
  expr->operand = std::move(bit);
  return expr;
}

ExprPtr Unary(char op, ExprPtr operand) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kUnary;
  expr->unary_op = op;
  expr->operand = std::move(operand);
  return expr;
}

bool Constant(const Expr& expr, const Values& values, int64_t* value) {
  std::string error;
  return EvalConstExpr(expr, values, value, &error);
}

ExprPtr Binary(char op, ExprPtr lhs, ExprPtr rhs) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kBinary;
  expr->op = op;
  expr->lhs = std::move(lhs);
  expr->rhs = std::move(rhs);
  int64_t value = 0;
  if (expr->lhs->kind == ExprKind::kNumber &&
      expr->rhs->kind == ExprKind::kNumber && Constant(*expr, {}, &value) &&
      value >= -0x7FFFFFFFll && value <= 0x7FFFFFFFll) {
    return Number(value);
  }
  return expr;
}

ExprPtr Index(ExprPtr base, ExprPtr index) {
  auto expr = std::make_unique<Expr>();
  expr->kind = ExprKind::kIndex;
  expr->base = std::move(base);
  expr->index = std::move(index);
  return expr;
}

Statement AssignTo(const std::string& name, ExprPtr value) {
  Statement stmt;
  stmt.kind = StatementKind::kAssign;
  stmt.assign.lhs = name;
  stmt.assign.rhs = std::move(value);
  stmt.assign.nonblocking = false;
  return stmt;
}

Statement Block(std::vector<Statement> body, const std::string& label = "") {
  Statement stmt;
  stmt.kind = StatementKind::kBlock;
  stmt.block = std::move(body);
  stmt.block_label = label;
  return stmt;
}

std::vector<ExprPtr*> Slots(SequentialAssign* assign) {
  std::vector<ExprPtr*> slots = {&assign->lhs_index, &assign->lhs_msb_expr,
                                 &assign->lhs_lsb_expr, &assign->rhs,
                                 &assign->delay};
  for (auto& index : assign->lhs_indices) {
    slots.push_back(&index);
  }
  return slots;
}

/// Every expression of a statement itself, not of the statements inside it.
std::vector<ExprPtr*> Slots(Statement* stmt) {
  std::vector<ExprPtr*> slots = Slots(&stmt->assign);
  for (auto* slot :
       {&stmt->for_init_rhs, &stmt->for_condition, &stmt->for_step_rhs,
        &stmt->while_condition, &stmt->repeat_count, &stmt->delay,
        &stmt->event_expr, &stmt->wait_condition, &stmt->condition,
        &stmt->case_expr}) {
    slots.push_back(slot);
  }
  for (auto& item : stmt->event_items) {
    slots.push_back(&item.expr);
  }
  for (auto& arg : stmt->task_args) {
    slots.push_back(&arg);
  }
  for (auto& item : stmt->case_items) {
    for (auto& label : item.labels) {
      slots.push_back(&label);
    }
  }
  return slots;
}

std::vector<std::vector<Statement>*> Bodies(Statement* stmt) {
  std::vector<std::vector<Statement>*> bodies = {
      &stmt->for_body,     &stmt->while_body,    &stmt->repeat_body,
      &stmt->delay_body,   &stmt->event_body,    &stmt->wait_body,
      &stmt->forever_body, &stmt->fork_branches, &stmt->then_branch,
      &stmt->else_branch,  &stmt->block,         &stmt->default_branch};
  for (auto& item : stmt->case_items) {
    bodies.push_back(&item.body);
  }
  return bodies;
}

std::vector<ExprPtr*> Parts(Expr* expr) {
  std::vector<ExprPtr*> parts;
  for (auto* part :
       {&expr->operand, &expr->lhs, &expr->rhs, &expr->condition,
        &expr->then_expr, &expr->else_expr, &expr->base, &expr->index,
        &expr->msb_expr, &expr->lsb_expr, &expr->repeat_expr}) {
    if (*part) {
      parts.push_back(part);
    }
  }
  for (auto& element : expr->elements) {
    parts.push_back(&element);
  }
  for (auto& arg : expr->call_args) {
    if (arg) {
      parts.push_back(&arg);
    }
  }
  return parts;
}

void ForEachStatement(std::vector<Statement>* statements,
                      const std::function<void(Statement*)>& visit) {
  for (auto& stmt : *statements) {
    visit(&stmt);
    for (auto* body : Bodies(&stmt)) {
      ForEachStatement(body, visit);
    }
  }
}

void ForEachExpr(ExprPtr* expr, const std::function<void(ExprPtr*)>& visit) {
  if (!*expr) {
    return;
  }
  for (auto* part : Parts(expr->get())) {
    ForEachExpr(part, visit);
  }
  visit(expr);
}

/// Every place of a module that holds an expression.
void ForEachSlot(Module* module, const std::function<void(ExprPtr*)>& visit) {
  auto statements = [&](std::vector<Statement>* body) {
    ForEachStatement(body, [&](Statement* stmt) {
      for (auto* slot : Slots(stmt)) {
        if (*slot) {
          visit(slot);
        }
      }
    });
  };
  auto one = [&](ExprPtr* slot) {
    if (*slot) {
      visit(slot);
    }
  };
  for (auto& assign : module->assigns) {
    one(&assign.rhs);
  }
  for (auto& sw : module->switches) {
    one(&sw.control);
    one(&sw.control_n);
  }
  for (auto& instance : module->instances) {
    for (auto& connection : instance.connections) {
      one(&connection.expr);
    }
  }
  for (auto& block : module->always_blocks) {
    statements(&block.statements);
  }
  for (auto& task : module->tasks) {
    statements(&task.body);
  }
  for (auto& func : module->functions) {
    statements(&func.body);
    one(&func.body_expr);
  }
  for (auto& check : module->timing_checks) {
    for (auto* event : {&check.data_event, &check.ref_event}) {
      one(&event->expr);
      one(&event->cond);
    }
    one(&check.check_cond);
  }
  for (auto& path : module->specify_paths) {
    one(&path.input_event.expr);
    one(&path.data_expr);
    one(&path.condition);
  }
}

SequentialAssign CopyAssign(const SequentialAssign& from) {
  SequentialAssign to;
  to.lhs = from.lhs;
  to.lhs_has_range = from.lhs_has_range;
  to.lhs_indexed_range = from.lhs_indexed_range;
  to.lhs_indexed_desc = from.lhs_indexed_desc;
  to.lhs_indexed_width = from.lhs_indexed_width;
  to.lhs_msb = from.lhs_msb;
  to.lhs_lsb = from.lhs_lsb;
  to.nonblocking = from.nonblocking;
  to.is_inertial = from.is_inertial;
  to.is_loop_exit = from.is_loop_exit;
  auto copy = [](const ExprPtr& expr) {
    return expr ? CloneExpr(*expr) : nullptr;
  };
  to.lhs_index = copy(from.lhs_index);
  to.lhs_msb_expr = copy(from.lhs_msb_expr);
  to.lhs_lsb_expr = copy(from.lhs_lsb_expr);
  to.rhs = copy(from.rhs);
  to.delay = copy(from.delay);
  for (const auto& index : from.lhs_indices) {
    to.lhs_indices.push_back(copy(index));
  }
  return to;
}

std::vector<Statement> CopyAll(const std::vector<Statement>& from);

Statement Copy(const Statement& from) {
  auto copy = [](const ExprPtr& expr) {
    return expr ? CloneExpr(*expr) : nullptr;
  };
  Statement to;
  to.kind = from.kind;
  to.case_kind = from.case_kind;
  to.assign = CopyAssign(from.assign);
  to.is_procedural = from.is_procedural;
  to.holds_value = from.holds_value;
  to.for_init_lhs = from.for_init_lhs;
  to.for_init_rhs = copy(from.for_init_rhs);
  to.for_condition = copy(from.for_condition);
  to.for_step_lhs = from.for_step_lhs;
  to.for_step_rhs = copy(from.for_step_rhs);
  to.for_body = CopyAll(from.for_body);
  to.while_condition = copy(from.while_condition);
  to.while_body = CopyAll(from.while_body);
  to.repeat_count = copy(from.repeat_count);
  to.repeat_body = CopyAll(from.repeat_body);
  to.delay = copy(from.delay);
  to.delay_body = CopyAll(from.delay_body);
  to.event_edge = from.event_edge;
  to.event_expr = copy(from.event_expr);
  for (const auto& item : from.event_items) {
    to.event_items.push_back(EventItem{item.edge, copy(item.expr)});
  }
  to.event_body = CopyAll(from.event_body);
  to.wait_condition = copy(from.wait_condition);
  to.wait_body = CopyAll(from.wait_body);
  to.forever_body = CopyAll(from.forever_body);
  to.fork_branches = CopyAll(from.fork_branches);
  to.disable_target = from.disable_target;
  to.task_name = from.task_name;
  for (const auto& arg : from.task_args) {
    to.task_args.push_back(copy(arg));
  }
  to.trigger_target = from.trigger_target;
  to.force_target = from.force_target;
  to.release_target = from.release_target;
  to.condition = copy(from.condition);
  to.then_branch = CopyAll(from.then_branch);
  to.else_branch = CopyAll(from.else_branch);
  to.block = CopyAll(from.block);
  to.block_label = from.block_label;
  to.case_expr = copy(from.case_expr);
  for (const auto& item : from.case_items) {
    CaseItem copied;
    for (const auto& label : item.labels) {
      copied.labels.push_back(copy(label));
    }
    copied.body = CopyAll(item.body);
    to.case_items.push_back(std::move(copied));
  }
  to.default_branch = CopyAll(from.default_branch);
  return to;
}

std::vector<Statement> CopyAll(const std::vector<Statement>& from) {
  std::vector<Statement> to;
  to.reserve(from.size());
  for (const auto& stmt : from) {
    to.push_back(Copy(stmt));
  }
  return to;
}

/// Gives names inside statements their new ones.
void Rename(std::vector<Statement>* statements, const Names& names) {
  auto change = [&](std::string* name) {
    auto it = names.find(*name);
    if (it != names.end()) {
      *name = it->second;
    }
  };
  ForEachStatement(statements, [&](Statement* stmt) {
    for (auto* name : {&stmt->assign.lhs, &stmt->for_init_lhs,
                       &stmt->for_step_lhs, &stmt->force_target,
                       &stmt->release_target}) {
      change(name);
    }
    for (auto* slot : Slots(stmt)) {
      ForEachExpr(slot, [&](ExprPtr* expr) {
        if ((*expr)->kind == ExprKind::kIdentifier) {
          change(&(*expr)->ident);
        }
      });
    }
  });
}

/// The values of the parameters as they stand in the module; an instance may
/// change them, but hardly whether a range counts up or down.
Values DefaultParameters(const Module& module) {
  Values values;
  for (const auto& param : module.parameters) {
    int64_t value = 0;
    if (param.value && !param.is_real && Constant(*param.value, values, &value)) {
      values[param.name] = value;
    }
  }
  return values;
}

// ---------------------------------------------------------------------------
// Ranges

/// "reg [0:7] a", "reg [7:4] b", "reg [7:0] m [4:7]": from here on bit 0 is the
/// rightmost and element 0 the first, whatever the declaration counts.
class Ranges {
 public:
  explicit Ranges(Module* module)
      : module_(module), values_(DefaultParameters(*module)) {
    for (const auto& net : module->nets) {
      Shape shape;
      shape.bits = Make(net.msb_expr, net.lsb_expr);
      for (const auto& dim : net.array_dims) {
        shape.dims.push_back(MakeDim(dim));
      }
      Add(net.name, std::move(shape));
    }
    for (const auto& port : module->ports) {
      Shape shape;
      shape.bits = Make(port.msb_expr, port.lsb_expr);
      if (shape.bits.odd && shapes_.count(port.name) == 0) {
        Add(port.name, std::move(shape));
      }
    }
    for (const auto& param : module->parameters) {
      Shape shape;
      shape.bits = Make(param.msb_expr, param.lsb_expr);
      if (shape.bits.odd) {
        Add(param.name, std::move(shape));
      }
    }
  }

  void Run() {
    for (auto& assign : module_->assigns) {
      const Shape* shape = Find(assign.lhs);
      for (size_t i = 0; shape && i < assign.lhs_elements.size(); ++i) {
        if (i < shape->dims.size()) {
          assign.lhs_elements[i] =
              Place(shape->dims[i], CloneExpr(*assign.lhs_elements[i]));
        }
      }
      if (shape && shape->bits.odd && assign.lhs_has_range) {
        const int64_t msb = Place(shape->bits, assign.lhs_msb);
        const int64_t lsb = Place(shape->bits, assign.lhs_lsb);
        assign.lhs_msb = static_cast<int>(std::max(msb, lsb));
        assign.lhs_lsb = static_cast<int>(std::min(msb, lsb));
        for (auto* bound : {&assign.lhs_msb_expr, &assign.lhs_lsb_expr}) {
          if (*bound) {
            *bound = Place(shape->bits, CloneExpr(**bound));
          }
        }
      }
    }
    for (auto& sw : module_->switches) {
      const Shape* a = sw.a_bit ? Find(sw.a) : nullptr;
      const Shape* b = sw.b_bit ? Find(sw.b) : nullptr;
      if (a) {
        sw.a_bit = Place(a->bits, CloneExpr(*sw.a_bit));
      }
      if (b) {
        sw.b_bit = Place(b->bits, CloneExpr(*sw.b_bit));
      }
    }
    for (auto& path : module_->specify_paths) {
      Target(&path.target);
    }
    for (auto& block : module_->always_blocks) {
      Statements(&block.statements);
    }
    for (auto& task : module_->tasks) {
      Statements(&task.body);
    }
    for (auto& func : module_->functions) {
      const auto outer = shapes_;
      auto local = [&](const std::string& name,
                       const std::shared_ptr<Expr>& msb,
                       const std::shared_ptr<Expr>& lsb) {
        shapes_.erase(name);
        Shape shape;
        shape.bits = Make(msb, lsb);
        Add(name, std::move(shape));
      };
      local(func.name, func.msb_expr, func.lsb_expr);
      for (const auto& arg : func.args) {
        local(arg.name, arg.msb_expr, arg.lsb_expr);
      }
      for (const auto& var : func.locals) {
        local(var.name, var.msb_expr, var.lsb_expr);
      }
      Statements(&func.body);
      Fix(&func.body_expr);
      shapes_ = outer;
    }
    // What is left are the expressions outside of statements.
    std::vector<AlwaysBlock> blocks = std::move(module_->always_blocks);
    std::vector<Task> tasks = std::move(module_->tasks);
    std::vector<Function> functions = std::move(module_->functions);
    module_->always_blocks.clear();
    module_->tasks.clear();
    module_->functions.clear();
    if (!shapes_.empty()) {
      ForEachSlot(module_, [&](ExprPtr* slot) { Fix(slot); });
    }
    module_->always_blocks = std::move(blocks);
    module_->tasks = std::move(tasks);
    module_->functions = std::move(functions);
  }

 private:
  struct Range {
    bool odd = false;  ///< Not [n:0].
    bool up = false;   ///< The left number is the smaller one.
    std::shared_ptr<Expr> msb;
    std::shared_ptr<Expr> lsb;
  };
  struct Shape {
    Range bits;
    std::vector<Range> dims;
  };

  Range Make(const std::shared_ptr<Expr>& msb,
             const std::shared_ptr<Expr>& lsb) const {
    Range range;
    int64_t left = 0;
    int64_t right = 0;
    if (!msb || !lsb || !Constant(*msb, values_, &left) ||
        !Constant(*lsb, values_, &right)) {
      return range;
    }
    range.odd = right != 0 || left < 0;
    range.up = left < right;
    range.msb = msb;
    range.lsb = lsb;
    return range;
  }

  /// Elements are counted from the smallest number.
  Range MakeDim(const ArrayDim& dim) const {
    Range range = Make(dim.msb_expr, dim.lsb_expr);
    if (range.up) {
      std::swap(range.msb, range.lsb);
      int64_t least = 0;
      range.up = false;
      range.odd = !Constant(*range.lsb, values_, &least) || least != 0;
    }
    return range;
  }

  void Add(const std::string& name, Shape shape) {
    bool odd = shape.bits.odd;
    for (const auto& dim : shape.dims) {
      odd = odd || dim.odd;
    }
    if (odd) {
      shapes_[name] = std::move(shape);
    }
  }

  const Shape* Find(const std::string& name) const {
    auto it = shapes_.find(name);
    return it == shapes_.end() ? nullptr : &it->second;
  }

  int64_t Place(const Range& range, int64_t number) const {
    int64_t lsb = 0;
    Constant(*range.lsb, values_, &lsb);
    return range.up ? lsb - number : number - lsb;
  }

  ExprPtr Place(const Range& range, ExprPtr number) const {
    if (!range.odd) {
      return number;
    }
    return range.up ? Binary('-', CloneExpr(*range.lsb), std::move(number))
                    : Binary('-', std::move(number), CloneExpr(*range.lsb));
  }

  void Select(const Range& range, bool indexed, bool* desc, int width,
              ExprPtr* msb, ExprPtr* lsb) const {
    if (!range.odd || !*msb) {
      return;
    }
    if (!*lsb) {  // one bit of an array element
      *msb = Place(range, std::move(*msb));
      return;
    }
    if (indexed) {
      ExprPtr low = Place(range, std::move(range.up ? *msb : *lsb));
      *msb = Binary('+', CloneExpr(*low), Number(width - 1));
      *lsb = std::move(low);
      *desc = false;
      return;
    }
    *msb = Place(range, std::move(*msb));
    *lsb = Place(range, std::move(*lsb));
  }

  void Bounds(const ExprPtr& msb, const ExprPtr& lsb, int* high,
              int* low) const {
    int64_t left = 0;
    int64_t right = 0;
    if (msb && lsb && Constant(*msb, values_, &left) &&
        Constant(*lsb, values_, &right)) {
      *high = static_cast<int>(left);
      *low = static_cast<int>(right);
    }
  }

  void Fix(ExprPtr* slot) {
    Expr* expr = slot->get();
    if (!expr) {
      return;
    }
    if (expr->kind != ExprKind::kIndex && expr->kind != ExprKind::kSelect) {
      for (auto* part : Parts(expr)) {
        Fix(part);
      }
      return;
    }
    std::vector<Expr*> chain;  // outermost first
    Expr* base = expr;
    while (base && (base->kind == ExprKind::kIndex ||
                    base->kind == ExprKind::kSelect)) {
      chain.push_back(base);
      Fix(&base->index);
      Fix(&base->msb_expr);
      Fix(&base->lsb_expr);
      if (!base->base) {
        return;
      }
      if (base->base->kind != ExprKind::kIndex &&
          base->base->kind != ExprKind::kSelect &&
          base->base->kind != ExprKind::kIdentifier) {
        Fix(&base->base);
        return;
      }
      base = base->base.get();
    }
    const Shape* shape = Find(base->ident);
    if (!shape) {
      return;
    }
    for (size_t i = 0; i < chain.size(); ++i) {
      Expr* node = chain[chain.size() - 1u - i];
      const Range& range =
          i < shape->dims.size() ? shape->dims[i] : shape->bits;
      if (node->kind == ExprKind::kIndex) {
        node->index = Place(range, std::move(node->index));
      } else {
        Select(range, node->indexed_range, &node->indexed_desc,
               node->indexed_width, &node->msb_expr, &node->lsb_expr);
        Bounds(node->msb_expr, node->lsb_expr, &node->msb, &node->lsb);
      }
    }
  }

  void Target(SequentialAssign* assign) {
    const Shape* shape = Find(assign->lhs);
    if (!shape) {
      return;
    }
    const size_t dims = shape->dims.size();
    if (assign->lhs_index) {
      assign->lhs_index = Place(dims > 0 ? shape->dims[0] : shape->bits,
                                std::move(assign->lhs_index));
    }
    for (size_t i = 0; i < assign->lhs_indices.size(); ++i) {
      assign->lhs_indices[i] =
          Place(i < dims ? shape->dims[i] : shape->bits,
                std::move(assign->lhs_indices[i]));
    }
    if (assign->lhs_has_range) {
      Select(shape->bits, assign->lhs_indexed_range, &assign->lhs_indexed_desc,
             assign->lhs_indexed_width, &assign->lhs_msb_expr,
             &assign->lhs_lsb_expr);
      Bounds(assign->lhs_msb_expr, assign->lhs_lsb_expr, &assign->lhs_msb,
             &assign->lhs_lsb);
    }
  }

  void Statements(std::vector<Statement>* statements) {
    if (shapes_.empty()) {
      return;
    }
    ForEachStatement(statements, [&](Statement* stmt) {
      for (auto* slot : Slots(stmt)) {
        Fix(slot);
      }
      Target(&stmt->assign);
      const std::string& task = stmt->task_name;
      if (task == "$readmemh" || task == "$readmemb" || task == "$writememh" ||
          task == "$writememb") {
        const Shape* shape =
            stmt->task_args.size() > 2 && stmt->task_args[1] &&
                    stmt->task_args[1]->kind == ExprKind::kIdentifier
                ? Find(stmt->task_args[1]->ident)
                : nullptr;
        for (size_t i = 2; shape && i < stmt->task_args.size(); ++i) {
          if (stmt->task_args[i] && !shape->dims.empty()) {
            stmt->task_args[i] =
                Place(shape->dims[0], std::move(stmt->task_args[i]));
          }
        }
      }
    });
  }

  Module* module_;
  Values values_;
  std::unordered_map<std::string, Shape> shapes_;
};

// ---------------------------------------------------------------------------
// Leaving a block

/// "disable b;" inside of b: a bit says that b is over, and nothing of b runs
/// from there on. Other uses of disable stay what they are.
class Leaves {
 public:
  explicit Leaves(Module* module) : module_(module) {}

  void Run() {
    for (auto& block : module_->always_blocks) {
      flag_owner_ = nullptr;
      function_ = nullptr;
      List(&block.statements, {});
    }
    for (auto& task : module_->tasks) {
      flag_owner_ = &task.nets;
      Routine(task.name, &task.body);
    }
    flag_owner_ = nullptr;
    for (auto& func : module_->functions) {
      function_ = &func;
      Routine(func.name, &func.body);
    }
  }

 private:
  using Labels = std::unordered_map<std::string, std::string>;
  using Flags = std::vector<std::string>;

  std::string NewFlag() {
    const std::string name = "__gpga_held_over_" + std::to_string(count_++);
    if (function_) {
      LocalVar flag;
      flag.name = name;
      flag.width = 1;
      function_->locals.push_back(std::move(flag));
      return name;
    }
    Net net;
    net.type = NetType::kReg;
    net.name = name;
    module_->nets.push_back(std::move(net));
    if (flag_owner_) {
      flag_owner_->push_back(name);
    }
    return name;
  }

  void Routine(const std::string& name, std::vector<Statement>* body) {
    Statement whole = Block(std::move(*body), name);
    One(&whole, {});
    *body = std::move(whole.block);
  }

  static void Add(const Flags& from, Flags* to) {
    for (const auto& flag : from) {
      if (std::count(to->begin(), to->end(), flag) == 0) {
        to->push_back(flag);
      }
    }
  }

  static ExprPtr Inside(const Flags& flags) {
    ExprPtr all;
    for (const auto& flag : flags) {
      ExprPtr one = Unary('!', Name(flag));
      all = all ? Binary('A', std::move(all), std::move(one)) : std::move(one);
    }
    return all;
  }

  static Statement When(ExprPtr condition, std::vector<Statement> body) {
    Statement stmt;
    stmt.kind = StatementKind::kIf;
    stmt.condition = std::move(condition);
    stmt.then_branch = std::move(body);
    return stmt;
  }

  Flags List(std::vector<Statement>* statements, const Labels& labels) {
    Flags all;
    for (size_t i = 0; i < statements->size(); ++i) {
      const Flags flags = One(&(*statements)[i], labels);
      if (flags.empty()) {
        continue;
      }
      Add(flags, &all);
      if (i + 1u < statements->size()) {
        std::vector<Statement> rest;
        for (size_t j = i + 1u; j < statements->size(); ++j) {
          rest.push_back(std::move((*statements)[j]));
        }
        statements->resize(i + 1u);
        Add(List(&rest, labels), &all);
        statements->push_back(When(Inside(flags), std::move(rest)));
      }
      break;
    }
    return all;
  }

  /// The bits that a statement may set for blocks around it.
  Flags One(Statement* stmt, const Labels& labels) {
    switch (stmt->kind) {
      case StatementKind::kDisable: {
        auto it = labels.find(stmt->disable_target);
        if (it == labels.end()) {
          return {};
        }
        const std::string flag = it->second;
        *stmt = AssignTo(flag, Number(1));
        return {flag};
      }
      case StatementKind::kBlock: {
        if (stmt->block_label.empty() ||
            !Leaves_(stmt->block, stmt->block_label)) {
          return List(&stmt->block, labels);
        }
        Labels inner = labels;
        const std::string flag = NewFlag();
        inner[stmt->block_label] = flag;
        Flags flags = List(&stmt->block, inner);
        stmt->block.insert(stmt->block.begin(), AssignTo(flag, Number(0)));
        flags.erase(std::remove(flags.begin(), flags.end(), flag), flags.end());
        return flags;
      }
      case StatementKind::kFor: {
        Flags flags = List(&stmt->for_body, labels);
        if (flags.empty()) {
          return flags;
        }
        std::vector<Statement> loop;
        loop.push_back(
            AssignTo(stmt->for_init_lhs, std::move(stmt->for_init_rhs)));
        std::vector<Statement> step;
        step.push_back(
            AssignTo(stmt->for_step_lhs, std::move(stmt->for_step_rhs)));
        Statement again;
        again.kind = StatementKind::kWhile;
        again.while_condition = Binary('A', Inside(flags),
                                       std::move(stmt->for_condition));
        again.while_body = std::move(stmt->for_body);
        again.while_body.push_back(When(Inside(flags), std::move(step)));
        loop.push_back(std::move(again));
        *stmt = Block(std::move(loop), stmt->block_label);
        return flags;
      }
      case StatementKind::kWhile: {
        Flags flags = List(&stmt->while_body, labels);
        if (!flags.empty()) {
          stmt->while_condition = Binary('A', Inside(flags),
                                         std::move(stmt->while_condition));
        }
        return flags;
      }
      case StatementKind::kForever: {
        Flags flags = List(&stmt->forever_body, labels);
        if (!flags.empty()) {
          Statement again;
          again.kind = StatementKind::kWhile;
          again.while_condition = Inside(flags);
          again.while_body = std::move(stmt->forever_body);
          *stmt = std::move(again);
        }
        return flags;
      }
      case StatementKind::kRepeat: {
        Flags flags = List(&stmt->repeat_body, labels);
        if (!flags.empty()) {
          std::vector<Statement> body = std::move(stmt->repeat_body);
          stmt->repeat_body.clear();
          stmt->repeat_body.push_back(When(Inside(flags), std::move(body)));
        }
        return flags;
      }
      case StatementKind::kFork: {
        for (auto& branch : stmt->fork_branches) {
          One(&branch, {});
        }
        return {};
      }
      default: {
        Flags flags;
        for (auto* body : Bodies(stmt)) {
          Add(List(body, labels), &flags);
        }
        return flags;
      }
    }
  }

  /// Is there a "disable label;" that its own process carries out?
  static bool Leaves_(const std::vector<Statement>& statements,
                      const std::string& label) {
    for (const auto& stmt : statements) {
      if (stmt.kind == StatementKind::kDisable &&
          stmt.disable_target == label) {
        return true;
      }
      if (stmt.kind == StatementKind::kFork ||
          (stmt.kind == StatementKind::kBlock && stmt.block_label == label)) {
        continue;
      }
      for (const auto* body :
           {&stmt.for_body, &stmt.while_body, &stmt.repeat_body,
            &stmt.delay_body, &stmt.event_body, &stmt.wait_body,
            &stmt.forever_body, &stmt.then_branch, &stmt.else_branch,
            &stmt.block, &stmt.default_branch}) {
        if (Leaves_(*body, label)) {
          return true;
        }
      }
      for (const auto& item : stmt.case_items) {
        if (Leaves_(item.body, label)) {
          return true;
        }
      }
    }
    return false;
  }

  Module* module_;
  Function* function_ = nullptr;
  std::vector<std::string>* flag_owner_ = nullptr;
  int count_ = 0;
};

/// "assign q = s;" and "force q = s;" in a process hold on until deassign or
/// release, and q follows s all that time: a process of its own says so again
/// at every change of the right side.
class Follows {
 public:
  explicit Follows(Module* module) : module_(module) {}

  void Run() {
    // A variable keeps the value that it has when deassign or release ends the
    // hold.
    Each([&](Statement* stmt) {
      if (stmt->kind != StatementKind::kRelease) {
        return;
      }
      const std::string target = Target(*stmt);
      for (const auto& net : module_->nets) {
        if (net.name != target || !net.array_dims.empty() ||
            net.type != NetType::kReg) {
          continue;
        }
        Net kept = net;
        kept.type = NetType::kReg;
        kept.name = "__gpga_held_kept_" + std::to_string(fresh_++);
        std::vector<Statement> all;
        all.push_back(AssignTo(kept.name, Name(target)));
        all.push_back(Copy(*stmt));
        all.push_back(AssignTo(target, Name(kept.name)));
        module_->nets.push_back(std::move(kept));
        *stmt = Block(std::move(all));
        return;
      }
    });
    for (int force = 0; force < 2; ++force) {
      force_ = force == 1;
      count_.clear();
      bits_.clear();
      Each([&](Statement* stmt) {
        if (Holds(*stmt)) {
          ++count_[Target(*stmt)];
        }
      });
      if (count_.empty()) {
        continue;
      }
      Each([&](Statement* stmt) {
        if (Holds(*stmt) && !IsConstant(stmt->assign.rhs)) {
          Net net;
          net.type = NetType::kReg;
          net.name = "__gpga_held_follow_" + std::to_string(fresh_++);
          bits_[Target(*stmt)].push_back(net.name);
          module_->nets.push_back(std::move(net));
        }
      });
      std::unordered_map<std::string, size_t> next;
      Each([&](Statement* stmt) {
        const bool holds = Holds(*stmt);
        if (!holds && !LetsGo(*stmt)) {
          return;
        }
        const auto it = bits_.find(Target(*stmt));
        if (it == bits_.end()) {
          return;
        }
        std::vector<Statement> all;
        std::string own;
        if (holds && !IsConstant(stmt->assign.rhs)) {
          own = it->second[next[it->first]++];
          Follow(own, *stmt);
        }
        for (const auto& bit : it->second) {
          all.push_back(AssignTo(bit, Number(bit == own ? 1 : 0)));
        }
        Statement same = Copy(*stmt);
        all.push_back(std::move(same));
        *stmt = Block(std::move(all));
      });
    }
    // They wait before anybody changes anything.
    module_->always_blocks.insert(module_->always_blocks.begin(),
                                  std::make_move_iterator(added_.begin()),
                                  std::make_move_iterator(added_.end()));
  }

 private:
  bool Holds(const Statement& stmt) const {
    return stmt.assign.rhs &&
           (force_ ? stmt.kind == StatementKind::kForce && !stmt.is_procedural
                   : stmt.is_procedural && (stmt.kind == StatementKind::kAssign ||
                                            stmt.kind == StatementKind::kForce));
  }
  bool LetsGo(const Statement& stmt) const {
    return stmt.kind == StatementKind::kRelease && stmt.is_procedural != force_;
  }
  static std::string Target(const Statement& stmt) {
    return !stmt.force_target.empty()     ? stmt.force_target
           : !stmt.release_target.empty() ? stmt.release_target
                                          : stmt.assign.lhs;
  }

  bool IsConstant(const ExprPtr& expr) const {
    bool constant = true;
    ExprPtr copy = CloneExpr(*expr);
    ForEachExpr(&copy, [&](ExprPtr* part) {
      if ((*part)->kind == ExprKind::kCall) {
        constant = constant && !(*part)->ident.empty() &&
                   (*part)->ident[0] == '$';
      }
      if ((*part)->kind == ExprKind::kIdentifier) {
        for (const auto& param : module_->parameters) {
          if (param.name == (*part)->ident) {
            return;
          }
        }
        constant = false;
      }
    });
    return constant;
  }

  /// Visits statements from the inside out, so that a visited one can be
  /// replaced.
  void Each(const std::function<void(Statement*)>& visit) {
    std::function<void(std::vector<Statement>*)> walk =
        [&](std::vector<Statement>* statements) {
          for (auto& stmt : *statements) {
            for (auto* body : Bodies(&stmt)) {
              walk(body);
            }
            visit(&stmt);
          }
        };
    for (auto& block : module_->always_blocks) {
      walk(&block.statements);
    }
    for (auto& task : module_->tasks) {
      walk(&task.body);
    }
  }

  void Follow(const std::string& bit, const Statement& stmt) {
    Statement wait;
    wait.kind = StatementKind::kEventControl;
    wait.event_expr = CloneExpr(*stmt.assign.rhs);
    Statement again;
    again.kind = StatementKind::kIf;
    again.condition = Binary('C', Name(bit), Number(1));
    again.then_branch.push_back(Copy(stmt));
    Statement forever;
    forever.kind = StatementKind::kForever;
    forever.forever_body.push_back(std::move(wait));
    forever.forever_body.push_back(std::move(again));
    AlwaysBlock block;
    block.edge = EdgeKind::kInitial;
    block.statements.push_back(std::move(forever));
    added_.push_back(std::move(block));
  }

  Module* module_;
  bool force_ = false;
  int fresh_ = 0;
  std::unordered_map<std::string, int> count_;
  std::unordered_map<std::string, std::vector<std::string>> bits_;
  std::vector<AlwaysBlock> added_;
};

/// "@* a = b;" inside of a process waits for b: the signals by their names.
void SpellOutEvents(Module* module) {
  std::unordered_map<std::string, bool> arrays;
  for (const auto& port : module->ports) {
    arrays.emplace(port.name, false);
  }
  for (const auto& net : module->nets) {
    arrays[net.name] = net.array_size > 0 || !net.array_dims.empty();
  }
  auto spell = [&](Statement* stmt) {
    if (stmt->kind != StatementKind::kEventControl || stmt->event_expr ||
        !stmt->event_items.empty()) {
      return;
    }
    std::unordered_set<std::string> known;
    ForEachStatement(&stmt->event_body, [&](Statement* inner) {
      for (auto* slot : Slots(inner)) {
        ForEachExpr(slot, [&](ExprPtr* expr) {
          const Expr* base = expr->get();
          while (base->kind == ExprKind::kIndex && base->base) {
            base = base->base.get();
          }
          if (base->kind != ExprKind::kIdentifier) {
            return;
          }
          auto it = arrays.find(base->ident);
          const bool path = base->ident.find('.') != std::string::npos;
          if ((it == arrays.end() && !path) ||
              (it != arrays.end() &&
               it->second != ((*expr)->kind == ExprKind::kIndex)) ||
              (!(it != arrays.end() && it->second) &&
               !known.insert(base->ident).second)) {
            return;
          }
          EventItem item;
          item.expr = CloneExpr(**expr);
          stmt->event_items.push_back(std::move(item));
        });
      }
    });
    if (stmt->event_items.size() == 1) {
      stmt->event_expr = std::move(stmt->event_items.front().expr);
      stmt->event_items.clear();
    }
  };
  for (auto& block : module->always_blocks) {
    ForEachStatement(&block.statements, spell);
  }
  for (auto& task : module->tasks) {
    ForEachStatement(&task.body, spell);
  }
}

/// "disable b;" from another process ends b only while b runs, a task that is
/// called at two places is two blocks, and the branches of a fork inside of b
/// are processes that end with it.
class Aborts {
 public:
  explicit Aborts(Module* module) : module_(module) {}

  void Run() {
    std::unordered_set<std::string> targets;
    for (auto& block : module_->always_blocks) {
      ForEachStatement(&block.statements, [&](Statement* stmt) {
        if (stmt->kind == StatementKind::kDisable) {
          targets.insert(stmt->disable_target);
        }
      });
    }
    if (targets.empty()) {
      return;
    }
    for (auto& block : module_->always_blocks) {
      Mark(&block.statements, targets, {});
    }
    for (auto& block : module_->always_blocks) {
      Change(&block.statements, {});
    }
  }

 private:
  struct Place {
    std::string label;
    std::string running;
    std::vector<std::string> inner;     ///< Marks of the places inside of it.
    std::vector<std::string> branches;  ///< Processes that begin inside of it.
  };

  /// A block around a statement; a branch of a fork is one too.
  struct Around {
    std::string label;
    bool branch = false;
  };

  Place* Find(const std::string& label) {
    for (auto& known : places_) {
      for (auto& place : known.second) {
        if (place.label == label) {
          return &place;
        }
      }
    }
    return nullptr;
  }

  void Mark(std::vector<Statement>* statements,
            const std::unordered_set<std::string>& targets,
            const std::vector<std::string>& outer) {
    for (auto& stmt : *statements) {
      std::vector<std::string> around = outer;
      const bool marked = (stmt.kind == StatementKind::kBlock ||
                           stmt.kind == StatementKind::kFork) &&
                          targets.count(stmt.block_label) > 0;
      if (marked && stmt.kind == StatementKind::kFork) {
        const std::string label = std::exchange(stmt.block_label, "");
        std::vector<Statement> one;
        one.push_back(std::move(stmt));
        stmt = Block(std::move(one), label);
      }
      if (marked) {
        Place place;
        place.label = stmt.block_label + "__" + std::to_string(count_);
        place.running = "__gpga_held_running_" + std::to_string(count_++);
        Net net;
        net.type = NetType::kReg;
        net.name = place.running;
        module_->nets.push_back(std::move(net));
        for (const auto& label : around) {
          Find(label)->inner.push_back(place.running);
        }
        around.push_back(place.label);
        places_[stmt.block_label].push_back(place);
        stmt.block_label = place.label;
      }
      if (stmt.kind == StatementKind::kFork && !around.empty()) {
        for (auto& branch : stmt.fork_branches) {
          const std::string name =
              "__gpga_branch_" + std::to_string(count_++);
          std::vector<Statement> one;
          one.push_back(std::move(branch));
          branch = Block(std::move(one), name);
          for (const auto& label : around) {
            Find(label)->branches.push_back(name);
          }
        }
      }
      for (auto* body : Bodies(&stmt)) {
        Mark(body, targets, around);
      }
      if (marked) {
        const std::string running = Find(stmt.block_label)->running;
        stmt.block.insert(stmt.block.begin(), AssignTo(running, Number(1)));
        stmt.block.push_back(AssignTo(running, Number(0)));
      }
    }
  }

  static Statement Disable(const std::string& label) {
    Statement end;
    end.kind = StatementKind::kDisable;
    end.disable_target = label;
    return end;
  }

  /// What ends `place` for a statement inside of `around`.
  std::vector<Statement> EndOf(const Place& place,
                               const std::vector<Around>& around) {
    std::vector<Statement> all;
    all.push_back(AssignTo(place.running, Number(0)));
    for (const auto& inner : place.inner) {
      all.push_back(AssignTo(inner, Number(0)));
    }
    std::vector<std::string> own;  // the branches that this statement is in
    bool inside = false;
    for (const auto& each : around) {
      if (inside && each.branch) {
        own.push_back(each.label);
      }
      inside = inside || each.label == place.label;
    }
    for (const auto& branch : place.branches) {
      if (std::count(own.begin(), own.end(), branch) == 0) {
        all.push_back(Disable(branch));
      }
    }
    for (size_t i = 0; i + 1 < own.size(); ++i) {
      all.push_back(Disable(own[i]));
    }
    all.push_back(Disable(place.label));
    if (!own.empty()) {
      all.push_back(Disable(own.back()));
    }
    return all;
  }

  void Change(std::vector<Statement>* statements,
              const std::vector<Around>& around) {
    for (auto& stmt : *statements) {
      if (stmt.kind == StatementKind::kDisable) {
        auto it = places_.find(stmt.disable_target);
        if (it == places_.end()) {
          continue;
        }
        std::vector<Statement> all;
        std::vector<Statement> last;  // what ends this statement as well
        for (const auto& place : it->second) {
          std::vector<Statement> end = EndOf(place, around);
          const bool inside =
              std::any_of(around.begin(), around.end(), [&](const Around& each) {
                return each.label == place.label;
              });
          if (inside) {
            for (auto& each : end) {
              last.push_back(std::move(each));
            }
            continue;
          }
          Statement choose;
          choose.kind = StatementKind::kIf;
          choose.condition = Binary('C', Name(place.running), Number(1));
          choose.then_branch = std::move(end);
          all.push_back(std::move(choose));
        }
        for (auto& each : last) {
          all.push_back(std::move(each));
        }
        stmt = Block(std::move(all));
        continue;
      }
      std::vector<Around> inner = around;
      if (stmt.kind == StatementKind::kBlock && !stmt.block_label.empty()) {
        inner.push_back(
            {stmt.block_label, stmt.block_label.rfind("__gpga_branch_", 0) == 0});
      }
      for (auto* body : Bodies(&stmt)) {
        Change(body, inner);
      }
    }
  }

  Module* module_;
  std::unordered_map<std::string, std::vector<Place>> places_;
  int count_ = 0;
};

// ---------------------------------------------------------------------------
// Tasks, functions and loops

class Calls {
 public:
  Calls(Program* program, Module* module, const LowerOptions& options)
      : program_(program), module_(module), options_(options),
        values_(DefaultParameters(*module)) {}

  void Run() {
    UseLocalPaths();
    TakeFunctions();
    WatchEvents();
    for (auto& assign : module_->assigns) {
      Drive(&assign.rhs);
    }
    for (auto& instance : module_->instances) {
      for (auto& connection : instance.connections) {
        Drive(&connection.expr);
      }
    }
    for (auto& sw : module_->switches) {
      Drive(&sw.control);
      Drive(&sw.control_n);
    }
    for (size_t i = 0; i < module_->always_blocks.size(); ++i) {
      std::vector<Statement> body =
          std::move(module_->always_blocks[i].statements);
      real_loops_ = module_->always_blocks[i].edge == EdgeKind::kInitial;
      Lower(&body);
      module_->always_blocks[i].statements = std::move(body);
    }
    for (auto& block : new_blocks_) {
      module_->always_blocks.push_back(std::move(block));
    }
    for (auto& func : module_->functions) {
      if (!HasToRun(func)) {
        CasesToIfs(&func.body);
      }
    }
    module_->tasks.clear();
  }

 private:
  // --- finding things

  const Function* FindFunction(const std::string& name) const {
    for (const auto& func : module_->functions) {
      if (func.name == name) {
        return &func;
      }
    }
    return nullptr;
  }

  const Module* FindModule(const std::string& name) const {
    for (const auto& module : program_->modules) {
      if (module.name == name) {
        return &module;
      }
    }
    return nullptr;
  }

  /// "u.v.inc": the task inc of the module that u.v is; `prefix` becomes "u.v.".
  const Task* FindTask(const std::string& name, std::string* prefix,
                       const Module** owner) const {
    const Module* where = module_;
    std::string rest = name;
    prefix->clear();
    while (where) {
      // "gen.show" is the task show of the generate block gen.
      const std::string plain = GenerateName(rest);
      for (const auto& task : where->tasks) {
        if (task.name == rest || task.name == plain) {
          *owner = where;
          return &task;
        }
      }
      where = Enter(where, &rest, prefix);
    }
    return nullptr;
  }

  /// Goes from a module into the instance that `rest` begins with, and takes its
  /// name off; `prefix` gets it. None if there is no such instance.
  const Module* Enter(const Module* where, std::string* rest,
                      std::string* prefix) const {
    for (size_t dot = rest->find('.'); dot != std::string::npos;
         dot = rest->find('.', dot + 1u)) {
      const std::string name = GenerateName(rest->substr(0, dot));
      for (const auto& instance : where->instances) {
        if (instance.name == name) {
          *prefix += name + ".";
          rest->erase(0, dot + 1u);
          return FindModule(instance.module_name);
        }
      }
    }
    return nullptr;
  }

  /// Names of a generate block have "__" where the source has a point.
  static std::string GenerateName(std::string name) {
    for (size_t dot = 0; (dot = name.find('.', dot)) != std::string::npos;) {
      name.replace(dot, 1, "__");
    }
    return name;
  }

  void Fail(const std::string& message) {
    module_->faults.push_back(message);
  }

  // --- names

  /// "task.x" and "u.task.x" name variables that are nets of their module.
  void UseLocalPaths() {
    auto find = [&](std::string* name) {
      if (name->find('.') == std::string::npos) {
        return;
      }
      const Module* where = module_;
      std::string prefix;
      std::string rest = *name;
      while (where) {
        auto it = where->local_paths.find(rest);
        if (it != where->local_paths.end()) {
          *name = prefix + it->second;
          return;
        }
        where = Enter(where, &rest, &prefix);
      }
      WatchVariable(name);
    };
    ForEachSlot(module_, [&](ExprPtr* slot) {
      ForEachExpr(slot, [&](ExprPtr* expr) {
        if ((*expr)->kind == ExprKind::kIdentifier) {
          find(&(*expr)->ident);
        }
      });
    });
    auto targets = [&](std::vector<Statement>* body) {
      ForEachStatement(body, [&](Statement* stmt) {
        find(&stmt->assign.lhs);
        find(&stmt->force_target);
        find(&stmt->release_target);
      });
    };
    for (auto& block : module_->always_blocks) {
      targets(&block.statements);
    }
    for (auto& task : module_->tasks) {
      targets(&task.body);
    }
  }

  /// "f.x" outside of the function f: its variable x becomes a net that every
  /// call of f uses, and f has to run.
  void WatchVariable(std::string* name) {
    const size_t dot = name->rfind('.');
    const Function* func = FindFunction(name->substr(0, dot));
    if (!func) {
      return;
    }
    const std::string rest = name->substr(dot + 1u);
    auto watch = [&](const auto& list) {
      for (const auto& var : list) {
        if (var.name != rest) {
          continue;
        }
        std::string& net = watched_[*name];
        if (net.empty()) {
          net = NewNet(func->name + "_" + rest, var.width, var.is_signed,
                       var.is_real, var.msb_expr, var.lsb_expr);
          has_to_run_[func->name] = true;
        }
        *name = net;
        return true;
      }
      return false;
    };
    if (!watch(func->args)) {
      watch(func->locals);
    }
  }

  std::string VariableOf(const Function& func, const std::string& name,
                         const std::function<std::string()>& fresh) const {
    auto it = watched_.find(func.name + "." + name);
    return it != watched_.end() ? it->second : fresh();
  }

  /// "u.twice(3)": this module gets a function "u.twice" of its own, whose
  /// signals are those of u.
  void TakeFunctions() {
    std::vector<std::string> open;
    auto look = [&](ExprPtr* slot) {
      ForEachExpr(slot, [&](ExprPtr* expr) {
        if ((*expr)->kind == ExprKind::kCall &&
            (*expr)->ident.find('.') != std::string::npos &&
            !FindFunction((*expr)->ident)) {
          open.push_back((*expr)->ident);
        }
      });
    };
    ForEachSlot(module_, look);
    for (size_t next = 0; next < open.size(); ++next) {
      const std::string name = open[next];
      if (FindFunction(name)) {
        continue;
      }
      const Module* where = module_;
      const Function* found = nullptr;
      std::string prefix;
      std::string rest = name;
      while (where) {
        for (const auto& func : where->functions) {
          found = func.name == rest || func.name == GenerateName(rest)
                      ? &func
                      : found;
        }
        if (found) {
          break;
        }
        where = Enter(where, &rest, &prefix);
      }
      if (!found || !where) {
        continue;  // elaboration says that nobody knows it
      }
      Function func;
      func.name = name;
      func.width = found->width;
      func.is_signed = found->is_signed;
      func.is_real = found->is_real;
      func.msb_expr = found->msb_expr;
      func.lsb_expr = found->lsb_expr;
      func.args = found->args;
      func.locals = found->locals;
      func.is_automatic = found->is_automatic;
      func.body = CopyAll(found->body);
      Names names;
      for (const auto& net : where->nets) {
        names[net.name] = prefix + net.name;
      }
      for (const auto& port : where->ports) {
        names[port.name] = prefix + port.name;
      }
      for (const auto& arg : func.args) {
        names.erase(arg.name);
      }
      for (const auto& var : func.locals) {
        names.erase(var.name);
      }
      for (const auto& net : found->block_nets) {
        const std::string own = CopyNet(*where, net, "local");
        names[net] = own;
        func.block_nets.push_back(own);
      }
      names[found->name] = name;
      Rename(&func.body, names);
      ForEachStatement(&func.body, [&](Statement* stmt) {
        for (auto* slot : Slots(stmt)) {
          ForEachExpr(slot, [&](ExprPtr* expr) {
            if ((*expr)->kind == ExprKind::kCall && !(*expr)->ident.empty() &&
                (*expr)->ident[0] != '$') {
              (*expr)->ident = prefix + (*expr)->ident;
              open.push_back((*expr)->ident);
            }
          });
        }
      });
      module_->functions.push_back(std::move(func));
    }
  }

  std::string Fresh(const std::string& what) {
    // No process waits for a change of these (see star_signals).
    std::string plain = what;
    std::replace(plain.begin(), plain.end(), '.', '_');
    return "__gpga_held_" + plain + "_" + std::to_string(fresh_++);
  }

  std::string NewNet(const std::string& what, int width, bool is_signed,
                     bool is_real, const std::shared_ptr<Expr>& msb,
                     const std::shared_ptr<Expr>& lsb,
                     const std::vector<ArrayDim>& dims = {}) {
    Net net;
    net.type = NetType::kReg;
    net.name = Fresh(what);
    net.width = is_real ? 64 : width;
    net.is_signed = is_signed;
    net.is_real = is_real;
    net.msb_expr = msb;
    net.lsb_expr = lsb;
    net.array_dims = dims;
    if (dims.size() == 1) {
      net.array_size = dims.front().size;
    }
    module_->nets.push_back(net);
    return net.name;
  }

  std::string CopyNet(const Module& owner, const std::string& name,
                      const std::string& what) {
    for (const auto& net : owner.nets) {
      if (net.name == name) {
        const Net copy = net;
        return NewNet(what, copy.width, copy.is_signed, copy.is_real,
                      copy.msb_expr, copy.lsb_expr, copy.array_dims);
      }
    }
    return NewNet(what, 1, false, false, nullptr, nullptr);
  }

  // --- named events in lists

  /// "@(posedge c or e)": a list can wait for signals only, so an event that is
  /// in one turns a bit whenever it happens.
  void WatchEvents() {
    std::unordered_set<std::string> events;
    for (const auto& event : module_->events) {
      events.insert(event.name);
    }
    if (events.empty()) {
      return;
    }
    Names bits;
    auto visit = [&](Statement* stmt) {
      for (auto& item : stmt->event_items) {
        if (item.expr && item.expr->kind == ExprKind::kIdentifier &&
            events.count(item.expr->ident) > 0) {
          std::string& bit = bits[item.expr->ident];
          if (bit.empty()) {
            Net net;
            net.type = NetType::kReg;
            net.name = "__gpga_event_" + item.expr->ident;
            module_->nets.push_back(net);
            bit = net.name;
          }
          item.expr->ident = bit;
          item.edge = EventEdgeKind::kAny;
        }
      }
    };
    auto trigger = [&](Statement* stmt) {
      auto it = stmt->kind == StatementKind::kEventTrigger
                    ? bits.find(stmt->trigger_target)
                    : bits.end();
      if (it == bits.end()) {
        return;
      }
      std::vector<Statement> both;
      both.push_back(Copy(*stmt));
      both.push_back(AssignTo(it->second, Unary('~', Name(it->second))));
      *stmt = Block(std::move(both));
    };
    for (const auto& pass : {std::function<void(Statement*)>(visit)}) {
      for (auto& block : module_->always_blocks) {
        ForEachStatement(&block.statements, pass);
      }
      for (auto& task : module_->tasks) {
        ForEachStatement(&task.body, pass);
      }
    }
    if (bits.empty()) {
      return;
    }
    std::function<void(std::vector<Statement>*)> wrap =
        [&](std::vector<Statement>* body) {
          for (auto& stmt : *body) {
            for (auto* inner : Bodies(&stmt)) {
              wrap(inner);
            }
            trigger(&stmt);
          }
        };
    for (auto& block : module_->always_blocks) {
      wrap(&block.statements);
    }
    for (auto& task : module_->tasks) {
      wrap(&task.body);
    }
    AlwaysBlock init;
    init.edge = EdgeKind::kInitial;
    init.is_decl_init = true;
    for (const auto& bit : bits) {
      init.statements.push_back(AssignTo(bit.second, Number(0)));
    }
    module_->always_blocks.insert(module_->always_blocks.begin(),
                                  std::move(init));
  }

  // --- which functions have to run

  /// A loop that elaboration can count: bounds of its variable and constants
  /// only, and nobody else changes the variable.
  bool Countable(const Statement& loop) const {
    bool good = loop.for_init_lhs == loop.for_step_lhs;
    auto check = [&](const ExprPtr& expr, bool with_variable) {
      if (!expr) {
        good = false;
        return;
      }
      ExprPtr copy = CloneExpr(*expr);
      ForEachExpr(&copy, [&](ExprPtr* part) {
        if ((*part)->kind == ExprKind::kIdentifier &&
            !(with_variable && (*part)->ident == loop.for_init_lhs) &&
            !IsParameter((*part)->ident)) {
          good = false;
        }
        if ((*part)->kind == ExprKind::kCall) {
          good = false;
        }
      });
    };
    check(loop.for_init_rhs, false);
    check(loop.for_condition, true);
    check(loop.for_step_rhs, true);
    std::vector<Statement> body = CopyAll(loop.for_body);
    ForEachStatement(&body, [&](Statement* stmt) {
      if (stmt->assign.lhs == loop.for_init_lhs ||
          stmt->for_init_lhs == loop.for_init_lhs ||
          stmt->kind == StatementKind::kTaskCall ||
          stmt->kind == StatementKind::kDisable) {
        good = good && stmt->kind == StatementKind::kTaskCall &&
               !stmt->task_name.empty() && stmt->task_name[0] == '$';
      }
    });
    return good;
  }

  bool IsParameter(const std::string& name) const {
    for (const auto& param : module_->parameters) {
      if (param.name == name) {
        return true;
      }
    }
    return false;
  }

  bool HasToRun(const Function& func) {
    auto known = has_to_run_.find(func.name);
    if (known != has_to_run_.end()) {
      return known->second;
    }
    has_to_run_[func.name] = true;  // for a call of itself
    bool runs = !func.block_nets.empty();
    std::unordered_set<std::string> own = {func.name};
    for (const auto& arg : func.args) {
      own.insert(arg.name);
    }
    for (const auto& var : func.locals) {
      own.insert(var.name);
    }
    std::vector<Statement> body = CopyAll(func.body);
    ForEachStatement(&body, [&](Statement* stmt) {
      switch (stmt->kind) {
        case StatementKind::kAssign:
          runs = runs || own.count(stmt->assign.lhs) == 0;
          break;
        case StatementKind::kIf:
        case StatementKind::kBlock:
          break;
        case StatementKind::kCase:
          runs = runs || stmt->case_kind != CaseKind::kCase;
          break;
        case StatementKind::kFor:
          runs = runs || !Countable(*stmt);
          break;
        case StatementKind::kRepeat: {
          int64_t count = 0;
          runs = runs || !Constant(*stmt->repeat_count, values_, &count);
          break;
        }
        default:
          runs = true;
          break;
      }
      for (auto* slot : Slots(stmt)) {
        ForEachExpr(slot, [&](ExprPtr* expr) {
          if ((*expr)->kind == ExprKind::kCall) {
            const Function* callee = FindFunction((*expr)->ident);
            runs = runs || IsHostFunction(**expr) || IsRandom(**expr) ||
                   (callee && HasToRun(*callee));
          }
        });
      }
    });
    has_to_run_[func.name] = runs;
    return runs;
  }

  /// The function that `expr` calls, if it has to run.
  const Function* RunningCall(const Expr& expr) {
    if (expr.kind != ExprKind::kCall || expr.ident.empty() ||
        expr.ident[0] == '$') {
      return nullptr;
    }
    const Function* func = FindFunction(expr.ident);
    return func && HasToRun(*func) ? func : nullptr;
  }

  /// Functions that the host carries out: "x = $feof(f);" is what the
  /// generators know, so anywhere else such a call gets a variable.
  static bool IsHostFunction(const Expr& expr) {
    static const std::unordered_set<std::string> names = {
        "$fopen",   "$fgetc",  "$fgets",  "$feof",          "$fscanf",
        "$sscanf",  "$ftell",  "$fseek",  "$ferror",        "$ungetc",
        "$fread",   "$rewind", "$test$plusargs", "$value$plusargs"};
    return expr.kind == ExprKind::kCall && names.count(expr.ident) > 0;
  }

  static bool IsRandom(const Expr& expr) {
    return expr.kind == ExprKind::kCall &&
           (expr.ident == "$random" || expr.ident == "$urandom" ||
            expr.ident == "$urandom_range");
  }

  /// The generator that the standard prints for $random (17.9.3): it takes the
  /// seed one step on, and the number comes from its upper 23 bits.
  ExprPtr NextRandom(const Expr& call, std::vector<Statement>* before) {
    const bool range = call.ident == "$urandom_range";
    ExprPtr seed;
    if (!range && !call.call_args.empty() && call.call_args[0]) {
      seed = CloneExpr(*call.call_args[0]);
    } else {
      Net shared;
      shared.type = NetType::kReg;
      shared.name = call.ident == "$random" ? kRandomSeed : kUrandomSeed;
      shared.width = 32;
      seed = Name(shared.name);
      bool known = false;
      for (const auto& net : module_->nets) {
        known = known || net.name == shared.name;
      }
      if (!known) {
        module_->nets.push_back(std::move(shared));
      }
    }
    auto wide = [&](const char* what) {
      return NewNet(what, 32, false, false, std::shared_ptr<Expr>(Number(31).release()),
                    Zero());
    };
    auto word = [](uint32_t value) {
      ExprPtr number = Number(0);
      number->number = value;
      number->value_bits = value;
      number->has_width = true;
      number->has_base = true;
      number->number_width = 32;
      number->is_signed = false;
      return number;
    };
    const std::string s = wide("seed");
    before->push_back(AssignTo(s, CloneExpr(*seed)));
    ExprPtr first = std::make_unique<Expr>();
    first->kind = ExprKind::kTernary;
    first->condition = Binary('E', Name(s), word(0));
    first->then_expr = word(259341593u);
    first->else_expr = Name(s);
    before->push_back(
        AssignTo(s, Binary('+', Binary('*', word(69069u), std::move(first)),
                           word(1u))));
    Store(*seed, Name(s), before);
    // (1.m * (1 + 2^-23) - 1) * 2^32 - 2^31, rounded down as doubles do it.
    const std::string m = wide("mantissa");
    before->push_back(AssignTo(m, Binary('r', Name(s), Number(9))));
    ExprPtr exact = Binary(
        'A', Binary('E', Binary('&', Name(m), word(16383u)), word(0)),
        Binary('O', Binary('<', Name(m), word(1u << 21)),
               Binary('A', Binary('G', Name(m), word(3u << 20)),
                      Binary('<', Name(m), word(1u << 22)))));
    ExprPtr one = std::make_unique<Expr>();
    one->kind = ExprKind::kTernary;
    one->condition = std::move(exact);
    one->then_expr = word(1u);
    one->else_expr = word(0);
    const std::string drawn =
        NewNet("random", 32, call.ident == "$random", false,
               std::shared_ptr<Expr>(Number(31).release()), Zero());
    const uint32_t offset = call.ident == "$random" ? 0x80000000u : 0u;
    before->push_back(AssignTo(
        drawn,
        Binary('-',
               Binary('+',
                      Binary('+',
                             Binary('l', Binary('+', Name(m), word(1u)),
                                    Number(9)),
                             Binary('r', Name(m), Number(14))),
                      word(offset)),
               std::move(one))));
    if (!range) {
      return Name(drawn);
    }
    const std::string low = wide("low");
    const std::string high = wide("high");
    auto bound = [&](size_t i) {
      return i < call.call_args.size() && call.call_args[i]
                 ? CloneExpr(*call.call_args[i])
                 : word(0);
    };
    auto choose = [&](ExprPtr a, ExprPtr b) {
      ExprPtr out = std::make_unique<Expr>();
      out->kind = ExprKind::kTernary;
      out->condition = Binary('<', CloneExpr(*a), CloneExpr(*b));
      out->then_expr = std::move(a);
      out->else_expr = std::move(b);
      return out;
    };
    before->push_back(AssignTo(low, bound(0)));
    before->push_back(AssignTo(high, bound(1)));
    before->push_back(AssignTo(s, choose(Name(low), Name(high))));
    before->push_back(AssignTo(
        high, Binary('+', Binary('-', Binary('+', Name(low), Name(high)),
                                 Binary('l', Name(s), Number(1))),
                     word(1u))));  // how many numbers
    ExprPtr all = std::make_unique<Expr>();
    all->kind = ExprKind::kTernary;
    all->condition = Binary('E', Name(high), word(0));
    all->then_expr = Name(drawn);
    all->else_expr =
        Binary('+', Name(s), Binary('%', Name(drawn), Name(high)));
    before->push_back(AssignTo(drawn, std::move(all)));
    return Name(drawn);
  }

  bool CallsRunning(const ExprPtr& slot) {
    if (!slot) {
      return false;
    }
    bool found = false;
    ExprPtr copy = CloneExpr(*slot);
    ForEachExpr(&copy, [&](ExprPtr* expr) {
      found = found || RunningCall(**expr) != nullptr ||
              IsHostFunction(**expr) || IsRandom(**expr);
    });
    return found;
  }

  /// "case (a) 1: b; 2: c; default: d; endcase" as if (a === 1) b; else ...
  static void CasesToIfs(std::vector<Statement>* statements) {
    for (auto& stmt : *statements) {
      for (auto* body : Bodies(&stmt)) {
        CasesToIfs(body);
      }
      if (stmt.kind != StatementKind::kCase || !stmt.case_expr) {
        continue;
      }
      // One unsigned number makes all of them unsigned.
      auto plain = [](const ExprPtr& expr) {
        return expr && expr->kind == ExprKind::kNumber && expr->has_base &&
               !expr->is_signed && !expr->is_real_literal;
      };
      bool no_signs = plain(stmt.case_expr);
      for (const auto& item : stmt.case_items) {
        for (const auto& label : item.labels) {
          no_signs = no_signs || plain(label);
        }
      }
      if (no_signs) {
        stmt.case_expr = Unary('U', std::move(stmt.case_expr));
        for (auto& item : stmt.case_items) {
          for (auto& label : item.labels) {
            label = Unary('U', std::move(label));
          }
        }
      }
      std::vector<Statement> rest = std::move(stmt.default_branch);
      for (size_t i = stmt.case_items.size(); i-- > 0;) {
        CaseItem& item = stmt.case_items[i];
        ExprPtr any;
        for (auto& label : item.labels) {
          ExprPtr same =
              Binary('C', CloneExpr(*stmt.case_expr), std::move(label));
          any = any ? Binary('O', std::move(any), std::move(same))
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
      stmt = Block(std::move(rest));
    }
  }

  // --- expressions

  /// Takes the calls out of an expression: what they do goes to `before`.
  void Hoist(ExprPtr* slot, std::vector<Statement>* before) {
    if (!CallsRunning(*slot)) {
      return;
    }
    ForEachExpr(slot, [&](ExprPtr* expr) {
      if (IsHostFunction(**expr)) {
        const std::string result = NewNet("host", 32, true, false, nullptr, nullptr);
        before->push_back(AssignTo(result, std::move(*expr)));
        *expr = Name(result);
        return;
      }
      if (IsRandom(**expr)) {
        ExprPtr drawn = NextRandom(**expr, before);
        *expr = std::move(drawn);
        return;
      }
      const Function* func = RunningCall(**expr);
      if (!func) {
        return;
      }
      if (func->args.size() != (*expr)->call_args.size()) {
        Fail("function '" + func->name + "' expects " +
             std::to_string(func->args.size()) + " argument(s)");
        *expr = Number(0);
        return;
      }
      if (Recursive(func->name)) {
        *expr = Name(RunMachine(func->name, "", *module_,
                                &(*expr)->call_args, before));
        return;
      }
      Names names;
      const std::string result =
          NewNet(func->name, func->width, func->is_signed, func->is_real,
                 func->msb_expr, func->lsb_expr);
      names[func->name] = result;
      std::vector<Statement> body;
      for (size_t i = 0; i < func->args.size(); ++i) {
        const auto& arg = func->args[i];
        names[arg.name] = VariableOf(*func, arg.name, [&] {
          return NewNet(arg.name, arg.width, arg.is_signed, arg.is_real,
                        arg.msb_expr, arg.lsb_expr);
        });
        body.push_back(AssignTo(names[arg.name],
                                std::move((*expr)->call_args[i])));
      }
      for (const auto& var : func->locals) {
        names[var.name] = VariableOf(*func, var.name, [&] {
          return NewNet(var.name, var.width, var.is_signed, var.is_real,
                        var.msb_expr, var.lsb_expr);
        });
      }
      for (const auto& net : func->block_nets) {
        names[net] = CopyNet(*module_, net, "local");
      }
      if (func->is_automatic) {
        body.push_back(AssignTo(result, Unknown()));
        for (const auto& var : func->locals) {
          if (!var.is_real) {
            body.push_back(AssignTo(names[var.name], Unknown()));
          }
        }
      }
      std::vector<Statement> inner = CopyAll(func->body);
      Rename(&inner, names);
      Lower(&inner);
      for (auto& stmt : inner) {
        body.push_back(std::move(stmt));
      }
      before->push_back(Block(std::move(body), func->name));
      *expr = Name(result);
    });
  }

  /// An expression outside of processes that has to run becomes a variable that
  /// a process of its own keeps up to date.
  void Drive(ExprPtr* slot) {
    if (!CallsRunning(*slot)) {
      return;
    }
    std::vector<ExprPtr*> calls;
    ForEachExpr(slot, [&](ExprPtr* expr) {
      if (RunningCall(**expr) || IsRandom(**expr)) {
        calls.push_back(expr);
      }
    });
    if (calls.empty()) {
      return;  // elaboration has the words for files outside of processes
    }
    ExprPtr* call = calls.back();  // the outermost
    const Function* func = RunningCall(**call);
    Function drawing;
    if (!func) {
      drawing.name = "random";
      drawing.width = 32;
      drawing.is_signed = (*call)->ident == "$random";
      func = &drawing;
    }
    Net net;
    net.type = NetType::kReg;
    std::string plain = func->name;
    std::replace(plain.begin(), plain.end(), '.', '_');
    net.name = "__gpga_run_" + plain + "_" + std::to_string(fresh_++);
    net.width = func->is_real ? 64 : func->width;
    net.is_signed = func->is_signed;
    net.is_real = func->is_real;
    net.msb_expr = func->msb_expr;
    net.lsb_expr = func->lsb_expr;
    module_->nets.push_back(net);
    std::unordered_set<std::string> read;
    ExprPtr copy = CloneExpr(**call);
    ForEachExpr(&copy, [&](ExprPtr* expr) {
      if ((*expr)->kind == ExprKind::kIdentifier &&
          !IsParameter((*expr)->ident)) {
        read.insert((*expr)->ident);
      }
    });
    if (func != &drawing) {
      CollectReads(func->name, &read);
    }
    std::vector<Statement> body;
    body.push_back(AssignTo(net.name, std::move(*call)));
    *call = Name(net.name);
    const bool outer = real_loops_;
    real_loops_ = true;
    Lower(&body);
    real_loops_ = outer;
    AlwaysBlock block;
    block.edge = EdgeKind::kInitial;
    if (!read.empty()) {
      Statement wait;
      wait.kind = StatementKind::kEventControl;
      for (const auto& name : read) {
        EventItem item;
        item.expr = Name(name);
        wait.event_items.push_back(std::move(item));
      }
      if (wait.event_items.size() == 1) {
        wait.event_expr = std::move(wait.event_items.front().expr);
        wait.event_items.clear();
      }
      body.push_back(std::move(wait));
      Statement forever;
      forever.kind = StatementKind::kForever;
      forever.forever_body = std::move(body);
      block.statements.push_back(std::move(forever));
    } else {
      block.statements = std::move(body);
    }
    new_blocks_.push_back(std::move(block));
    Drive(slot);  // another one beside it
  }

  /// Signals of the module that a function reads besides its arguments.
  void CollectReads(const std::string& name,
                    std::unordered_set<std::string>* read,
                    std::unordered_set<std::string>* seen = nullptr) {
    std::unordered_set<std::string> visited;
    if (!seen) {
      seen = &visited;
    }
    const Function* func = FindFunction(name);
    if (!func || !seen->insert(name).second) {
      return;
    }
    std::unordered_set<std::string> own = {func->name};
    for (const auto& arg : func->args) {
      own.insert(arg.name);
    }
    for (const auto& var : func->locals) {
      own.insert(var.name);
    }
    own.insert(func->block_nets.begin(), func->block_nets.end());
    std::vector<Statement> body = CopyAll(func->body);
    ForEachStatement(&body, [&](Statement* stmt) {
      if (stmt->kind == StatementKind::kAssign) {
        own.insert(stmt->assign.lhs);  // what it writes does not start it again
      }
    });
    ForEachStatement(&body, [&](Statement* stmt) {
      for (auto* slot : Slots(stmt)) {
        ForEachExpr(slot, [&](ExprPtr* expr) {
          if ((*expr)->kind == ExprKind::kIdentifier &&
              own.count((*expr)->ident) == 0 && !IsParameter((*expr)->ident)) {
            for (const auto& net : module_->nets) {
              if (net.name == (*expr)->ident && net.array_dims.empty()) {
                read->insert(net.name);
              }
            }
          }
          if ((*expr)->kind == ExprKind::kCall) {
            CollectReads((*expr)->ident, read, seen);
          }
        });
      }
    });
  }

  // --- statements

  void Lower(std::vector<Statement>* statements) {
    std::vector<Statement> out;
    out.reserve(statements->size());
    for (auto& stmt : *statements) {
      LowerOne(std::move(stmt), &out);
    }
    *statements = std::move(out);
  }

  static bool Waits(const std::vector<Statement>& statements) {
    std::vector<Statement> copy = CopyAll(statements);
    bool waits = false;
    ForEachStatement(&copy, [&](Statement* stmt) {
      switch (stmt->kind) {
        case StatementKind::kDelay:
        case StatementKind::kEventControl:
        case StatementKind::kWait:
        case StatementKind::kForever:
        case StatementKind::kFork:
          waits = true;
          break;
        default:
          waits = waits || (stmt->kind == StatementKind::kAssign &&
                            stmt->assign.delay && !stmt->assign.nonblocking);
          break;
      }
    });
    return waits;
  }

  void LowerOne(Statement stmt, std::vector<Statement>* out) {
    if (stmt.kind == StatementKind::kTaskCall && !stmt.task_name.empty() &&
        stmt.task_name[0] != '$') {
      CallTask(&stmt, out);
      return;
    }
    if (stmt.kind == StatementKind::kTaskCall && stmt.task_args.size() > 0 &&
        stmt.task_args[0] &&
        (stmt.task_name == "$swrite" || stmt.task_name == "$swriteb" ||
         stmt.task_name == "$swriteo" || stmt.task_name == "$swriteh" ||
         stmt.task_name == "$sformat")) {
      WriteText(&stmt, out);
      return;
    }
    if (stmt.kind == StatementKind::kFor) {
      const bool calls =
          CallsRunning(stmt.for_condition) || CallsRunning(stmt.for_step_rhs);
      if (real_loops_ || calls || !Countable(stmt) || Waits(stmt.for_body)) {
        // for (i = a; b; i = c) d   is   i = a; while (b) begin d; i = c; end
        std::vector<Statement> loop;
        LowerOne(AssignTo(stmt.for_init_lhs, std::move(stmt.for_init_rhs)),
                 &loop);
        Statement again;
        again.kind = StatementKind::kWhile;
        again.while_condition = std::move(stmt.for_condition);
        again.while_body = std::move(stmt.for_body);
        again.while_body.push_back(
            AssignTo(stmt.for_step_lhs, std::move(stmt.for_step_rhs)));
        LowerOne(std::move(again), &loop);
        out->push_back(Block(std::move(loop), stmt.block_label));
        return;
      }
      Lower(&stmt.for_body);
      out->push_back(std::move(stmt));
      return;
    }
    if (stmt.kind == StatementKind::kRepeat && stmt.repeat_count) {
      int64_t count = 0;
      const bool known = Constant(*stmt.repeat_count, values_, &count);
      const bool few = known && count <= 4;
      if (!few && (real_loops_ || !known || Waits(stmt.repeat_body))) {
        const std::string left = NewNet("left", 64, true, false, nullptr, nullptr);
        LowerOne(AssignTo(left, std::move(stmt.repeat_count)), out);
        Statement again;
        again.kind = StatementKind::kWhile;
        again.while_condition = Binary('>', Name(left), Number(0));
        again.while_body = std::move(stmt.repeat_body);
        again.while_body.push_back(
            AssignTo(left, Binary('-', Name(left), Number(1))));
        LowerOne(std::move(again), out);
        return;
      }
    }
    if (stmt.kind == StatementKind::kWhile) {
      if (CallsRunning(stmt.while_condition)) {
        std::vector<Statement> before;
        Hoist(&stmt.while_condition, &before);
        Lower(&stmt.while_body);
        for (auto& again : CopyAll(before)) {
          stmt.while_body.push_back(std::move(again));
        }
        for (auto& first : before) {
          out->push_back(std::move(first));
        }
      } else {
        Lower(&stmt.while_body);
      }
      out->push_back(std::move(stmt));
      return;
    }
    if (stmt.kind == StatementKind::kWait ||
        stmt.kind == StatementKind::kEventControl) {
      Drive(&stmt.wait_condition);
      Drive(&stmt.event_expr);
      for (auto& item : stmt.event_items) {
        Drive(&item.expr);
      }
    }
    std::vector<Statement> before;
    if (stmt.kind == StatementKind::kAssign && !stmt.assign.nonblocking &&
        !stmt.assign.delay && stmt.assign.rhs &&
        IsHostFunction(*stmt.assign.rhs)) {
      Expr& call = *stmt.assign.rhs;
      for (auto& arg : call.call_args) {
        if (arg) {
          Hoist(&arg, &before);
        }
      }
      if (call.ident == "$rewind") {  // the generators know the task alone
        Statement rewind;
        rewind.kind = StatementKind::kTaskCall;
        rewind.task_name = "$rewind";
        rewind.task_args = std::move(call.call_args);
        before.push_back(std::move(rewind));
        stmt.assign.rhs = Number(0);
        for (auto& each : before) {
          out->push_back(std::move(each));
        }
        out->push_back(std::move(stmt));
        return;
      }
      // The host writes to variables; an element or a part gets its value from
      // one. What the host reads (names, numbers) may be worked out before.
      std::vector<Statement> after;
      const bool scans = call.ident == "$fscanf" || call.ident == "$sscanf";
      for (size_t i = 0; i < call.call_args.size(); ++i) {
        ExprPtr& arg = call.call_args[i];
        if (!arg || (arg->kind != ExprKind::kIndex &&
                     arg->kind != ExprKind::kSelect &&
                     arg->kind != ExprKind::kConcat)) {
          continue;
        }
        const bool writes = (scans && i >= 2) ||
                            (call.ident == "$fgets" && i == 0) ||
                            (call.ident == "$value$plusargs" && i == 1);
        if (!writes && (call.ident != "$fopen" && call.ident != "$sscanf")) {
          continue;
        }
        ExprPtr top = arg->kind == ExprKind::kConcat
                          ? CloneExpr(*Whole(*arg))
                          : Binary('-', WidthOf(*arg), Number(1));
        const std::string name =
            NewNet("host", 1, false, false,
                   std::shared_ptr<Expr>(top.release()), Zero());
        before.push_back(AssignTo(name, CloneExpr(*arg)));
        if (writes) {
          Store(*arg, Name(name), &after);
        }
        arg = Name(name);
      }
      for (auto& first : before) {
        out->push_back(std::move(first));
      }
      out->push_back(std::move(stmt));
      for (auto& each : after) {
        out->push_back(std::move(each));
      }
      return;
    }
    for (auto* slot : Slots(&stmt)) {
      if (*slot) {
        Hoist(slot, &before);
      }
    }
    if (stmt.kind == StatementKind::kDelay ||
        stmt.kind == StatementKind::kEventControl ||
        stmt.kind == StatementKind::kWait) {
      // "#1 a = b;" is "#1; a = b;"
      std::vector<Statement> after;
      for (auto* body : Bodies(&stmt)) {
        Lower(body);
        for (auto& each : *body) {
          after.push_back(std::move(each));
        }
        body->clear();
      }
      for (auto& first : before) {
        out->push_back(std::move(first));
      }
      out->push_back(std::move(stmt));
      for (auto& each : after) {
        out->push_back(std::move(each));
      }
      return;
    }
    if (stmt.kind == StatementKind::kFork) {
      for (auto& branch : stmt.fork_branches) {
        std::vector<Statement> one;
        LowerOne(std::move(branch), &one);
        branch = one.size() == 1 ? std::move(one.front()) : Block(std::move(one));
      }
    } else {
      for (auto* body : Bodies(&stmt)) {
        Lower(body);
      }
    }
    for (auto& first : before) {
      out->push_back(std::move(first));
    }
    out->push_back(std::move(stmt));
  }

  /// "$swrite(s, ...)" writes to a file that is only a text at the host, one for
  /// each process, and reads it back into s.
  void WriteText(Statement* stmt, std::vector<Statement>* out) {
    ExprPtr target = std::move(stmt->task_args[0]);
    std::string name = target->ident;
    const bool plain = target->kind == ExprKind::kIdentifier;
    if (!plain) {
      ExprPtr top = Binary('-', WidthOf(*target), Number(1));
      name = NewNet("text", 1, false, false,
                    std::shared_ptr<Expr>(top.release()), Zero());
    }
    auto file = [] {
      ExprPtr number = Number(0);
      number->number = number->value_bits = 0xFFFFFFFFull;
      number->is_signed = false;
      return number;
    };
    Statement write;
    write.kind = StatementKind::kTaskCall;
    write.task_name = stmt->task_name == "$sformat"
                          ? "$fwrite"
                          : "$fwrite" + stmt->task_name.substr(7);
    write.task_args = std::move(stmt->task_args);
    write.task_args[0] = file();
    LowerOne(std::move(write), out);
    auto read = std::make_unique<Expr>();
    read->kind = ExprKind::kCall;
    read->ident = "$fscanf";
    read->call_args.push_back(file());
    auto format = std::make_unique<Expr>();
    format->kind = ExprKind::kString;
    format->string_value = "%s";
    read->call_args.push_back(std::move(format));
    read->call_args.push_back(Name(name));
    out->push_back(AssignTo(NewNet("host", 32, true, false, nullptr, nullptr),
                            std::move(read)));
    if (!plain) {
      Store(*target, Name(name), out);
    }
  }

  // --- tasks

  /// value -> target, where target is what stands left of "=".
  void Store(const Expr& target, ExprPtr value, std::vector<Statement>* out) {
    Statement stmt = AssignTo("", std::move(value));
    SequentialAssign& assign = stmt.assign;
    const Expr* expr = &target;
    if (expr->kind == ExprKind::kConcat) {
      // From the right: each part takes what the parts right of it leave.
      const std::string whole = NewNet("parts", 0, false, false,
                                       Whole(target), Zero());
      out->push_back(AssignTo(whole, std::move(assign.rhs)));
      ExprPtr below = Number(0);
      for (size_t i = target.elements.size(); i-- > 0;) {
        const Expr& element = *target.elements[i];
        Store(element, Binary('r', Name(whole), CloneExpr(*below)), out);
        below = Binary('+', std::move(below), WidthOf(element));
      }
      return;
    }
    if (expr->kind == ExprKind::kSelect) {
      assign.lhs_has_range = true;
      assign.lhs_indexed_range = expr->indexed_range;
      assign.lhs_indexed_desc = expr->indexed_desc;
      assign.lhs_indexed_width = expr->indexed_width;
      assign.lhs_msb = expr->msb;
      assign.lhs_lsb = expr->lsb;
      if (expr->msb_expr) {
        assign.lhs_msb_expr = CloneExpr(*expr->msb_expr);
      }
      if (expr->lsb_expr) {
        assign.lhs_lsb_expr = CloneExpr(*expr->lsb_expr);
      }
      expr = expr->base.get();
    }
    std::vector<ExprPtr> indexes;
    while (expr && expr->kind == ExprKind::kIndex) {
      indexes.insert(indexes.begin(), CloneExpr(*expr->index));
      expr = expr->base.get();
    }
    if (!expr || expr->kind != ExprKind::kIdentifier) {
      Fail("a task's output needs a variable");
      return;
    }
    assign.lhs = expr->ident;
    if (indexes.size() == 1) {
      assign.lhs_index = std::move(indexes.front());
    } else {
      assign.lhs_indices = std::move(indexes);
    }
    out->push_back(std::move(stmt));
  }

  static std::shared_ptr<Expr> Zero() {
    return std::shared_ptr<Expr>(Number(0).release());
  }

  std::shared_ptr<Expr> Whole(const Expr& concat) {
    ExprPtr sum = Number(-1);
    for (const auto& element : concat.elements) {
      sum = Binary('+', std::move(sum), WidthOf(*element));
    }
    return std::shared_ptr<Expr>(sum.release());
  }

  ExprPtr WidthOf(const Expr& target) {
    if (target.kind == ExprKind::kString) {
      return Number(static_cast<int64_t>(target.string_value.size() * 8u));
    }
    if (target.kind == ExprKind::kNumber) {
      return Number(target.has_width ? target.number_width : 32);
    }
    if (target.kind == ExprKind::kSelect) {
      if (target.indexed_range) {
        return Number(target.indexed_width);
      }
      return Binary('+', Binary('-', CloneExpr(*target.msb_expr),
                                CloneExpr(*target.lsb_expr)),
                    Number(1));
    }
    const Expr* base = &target;
    size_t indexes = 0;
    while (base->kind == ExprKind::kIndex && base->base) {
      base = base->base.get();
      ++indexes;
    }
    for (const auto& net : module_->nets) {
      if (net.name == base->ident) {
        if (indexes > net.array_dims.size()) {
          return Number(1);
        }
        if (net.msb_expr && net.lsb_expr) {
          return Binary('+', Binary('-', CloneExpr(*net.msb_expr),
                                    CloneExpr(*net.lsb_expr)),
                        Number(1));
        }
        return Number(net.width);
      }
    }
    return Number(1);
  }

  void CallTask(Statement* call, std::vector<Statement>* out) {
    std::string prefix;
    const Module* owner = nullptr;
    const Task* task = FindTask(call->task_name, &prefix, &owner);
    if (!task) {
      Fail("unknown task '" + call->task_name + "'");
      return;
    }
    if (task->args.size() != call->task_args.size()) {
      Fail("task '" + call->task_name + "' expects " +
           std::to_string(task->args.size()) + " argument(s)");
      return;
    }
    std::vector<Statement> before;
    for (size_t i = 0; i < task->args.size(); ++i) {
      if (task->args[i].dir != TaskArgDir::kOutput) {
        Hoist(&call->task_args[i], &before);
      }
    }
    for (auto& first : before) {
      out->push_back(std::move(first));
    }
    if (prefix.empty() && Recursive(task->name)) {
      RunMachine(task->name, prefix, *owner, &call->task_args, out);
      return;
    }
    if (std::count(open_.begin(), open_.end(), prefix + task->name) > 0) {
      Fail("task '" + call->task_name + "' of another instance calls itself");
      return;
    }
    open_.push_back(prefix + task->name);
    Names names;
    std::vector<Statement> body;
    if (task->is_automatic) {
      for (const auto& net : task->nets) {
        names[net] = CopyNet(*owner, net, "local");
      }
    } else if (!prefix.empty()) {
      for (const auto& net : task->nets) {
        names[net] = prefix + net;
      }
    }
    if (!prefix.empty()) {
      for (const auto& net : owner->nets) {
        names.emplace(net.name, prefix + net.name);
      }
      for (const auto& port : owner->ports) {
        names.emplace(port.name, prefix + port.name);
      }
    }
    auto named = [&](const std::string& name) {
      auto it = names.find(name);
      return it == names.end() ? name : it->second;
    };
    std::unordered_set<std::string> given;
    for (size_t i = 0; i < task->args.size(); ++i) {
      if (task->args[i].dir != TaskArgDir::kOutput) {
        given.insert(task->args[i].name);
        body.push_back(AssignTo(named(task->args[i].name),
                                CloneExpr(*call->task_args[i])));
      }
    }
    if (task->is_automatic) {
      for (const auto& net : task->nets) {
        for (const auto& declared : owner->nets) {
          if (declared.name == net && given.count(net) == 0 &&
              declared.array_dims.empty() && !declared.is_real) {
            body.push_back(AssignTo(named(net), Unknown()));
            break;
          }
        }
      }
    }
    std::vector<Statement> inner = CopyAll(task->body);
    if (!prefix.empty()) {
      ForEachStatement(&inner, [&](Statement* stmt) {
        if (stmt->kind == StatementKind::kTaskCall &&
            !stmt->task_name.empty() && stmt->task_name[0] != '$') {
          stmt->task_name = prefix + stmt->task_name;
        }
        if (!stmt->trigger_target.empty()) {
          stmt->trigger_target = prefix + stmt->trigger_target;
        }
      });
    }
    Rename(&inner, names);
    Lower(&inner);
    std::vector<Statement> labelled;
    for (auto& stmt : inner) {
      labelled.push_back(std::move(stmt));
    }
    body.push_back(Block(std::move(labelled), task->name));
    for (size_t i = 0; i < task->args.size(); ++i) {
      if (task->args[i].dir != TaskArgDir::kInput) {
        Store(*call->task_args[i], Name(named(task->args[i].name)), &body);
      }
    }
    out->push_back(Block(std::move(body)));
    open_.pop_back();
  }

  // --- recursion

  void Callees(const std::string& name, std::unordered_set<std::string>* out) {
    std::vector<Statement> body;
    if (const Function* func = FindFunction(name)) {
      body = CopyAll(func->body);
    }
    for (const auto& task : module_->tasks) {
      if (task.name == name) {
        body = CopyAll(task.body);
      }
    }
    ForEachStatement(&body, [&](Statement* stmt) {
      if (stmt->kind == StatementKind::kTaskCall && !stmt->task_name.empty() &&
          stmt->task_name[0] != '$') {
        out->insert(stmt->task_name);
      }
      for (auto* slot : Slots(stmt)) {
        ForEachExpr(slot, [&](ExprPtr* expr) {
          if ((*expr)->kind == ExprKind::kCall &&
              FindFunction((*expr)->ident)) {
            out->insert((*expr)->ident);
          }
        });
      }
    });
  }

  std::unordered_set<std::string> Reachable(const std::string& name) {
    std::unordered_set<std::string> reached;
    std::vector<std::string> open = {name};
    while (!open.empty()) {
      const std::string next = open.back();
      open.pop_back();
      std::unordered_set<std::string> callees;
      Callees(next, &callees);
      for (const auto& callee : callees) {
        if (reached.insert(callee).second) {
          open.push_back(callee);
        }
      }
    }
    return reached;
  }

  bool Recursive(const std::string& name) {
    auto known = recursive_.find(name);
    if (known == recursive_.end()) {
      known = recursive_.emplace(name, Reachable(name).count(name) > 0).first;
    }
    return known->second;
  }

  /// A variable of a task or function inside a machine.
  struct Variable {
    std::string array;  ///< One element for every call that is open.
    bool is_real = false;
  };
  struct Routine {
    std::string name;
    std::unordered_map<std::string, Variable> variables;
    std::vector<std::string> args;
    std::vector<TaskArgDir> dirs;
    std::string result;  ///< Name of the array with the result of a function.
    std::vector<Statement> body;
    size_t entry = 0;
    size_t exit = 0;
    bool built = false;
  };
  struct Machine {
    std::string pc;
    std::string sp;
    std::string back;  ///< Where each open call goes on.
    std::vector<std::vector<Statement>> steps;
    std::unordered_map<std::string, Routine> routines;
    std::vector<std::string> open;
    size_t done = 0;
  };

  std::shared_ptr<Expr> DepthMinusOne() const {
    return std::shared_ptr<Expr>(Number(options_.recursion_depth - 1).release());
  }

  std::string NewStack(const std::string& what, int width, bool is_signed,
                       bool is_real, const std::shared_ptr<Expr>& msb,
                       const std::shared_ptr<Expr>& lsb) {
    return NewNet(what, width, is_signed, is_real, msb, lsb,
                  {ArrayDim{options_.recursion_depth, DepthMinusOne(), Zero()}});
  }

  Routine& AddRoutine(Machine* machine, const std::string& name) {
    auto known = machine->routines.find(name);
    if (known != machine->routines.end()) {
      return known->second;
    }
    Routine& routine = machine->routines[name];
    routine.name = name;
    auto add = [&](const std::string& var, int width, bool is_signed,
                   bool is_real, const std::shared_ptr<Expr>& msb,
                   const std::shared_ptr<Expr>& lsb) {
      Variable variable;
      variable.is_real = is_real;
      variable.array = NewStack(name, width, is_signed, is_real, msb, lsb);
      routine.variables[var] = variable;
      return variable.array;
    };
    if (const Function* func = FindFunction(name)) {
      routine.result = add(func->name, func->width, func->is_signed,
                           func->is_real, func->msb_expr, func->lsb_expr);
      for (const auto& arg : func->args) {
        routine.args.push_back(add(arg.name, arg.width, arg.is_signed,
                                   arg.is_real, arg.msb_expr, arg.lsb_expr));
        routine.dirs.push_back(TaskArgDir::kInput);
      }
      for (const auto& var : func->locals) {
        add(var.name, var.width, var.is_signed, var.is_real, var.msb_expr,
            var.lsb_expr);
      }
      for (const auto& net : func->block_nets) {
        AddNet(net, add);
      }
      routine.body = CopyAll(func->body);
    }
    for (const auto& task : module_->tasks) {
      if (task.name != name) {
        continue;
      }
      for (const auto& net : task.nets) {
        AddNet(net, add);
      }
      for (const auto& arg : task.args) {
        routine.args.push_back(routine.variables[arg.name].array);
        routine.dirs.push_back(arg.dir);
      }
      routine.body = CopyAll(task.body);
    }
    routine.entry = NewStep(machine);
    routine.exit = NewStep(machine);
    machine->open.push_back(name);
    return routine;
  }

  template <typename Add>
  void AddNet(const std::string& name, const Add& add) {
    for (const auto& net : module_->nets) {
      if (net.name == name) {
        const Net copy = net;
        if (!copy.array_dims.empty()) {
          Fail("an array inside a recursive task or function is not supported: '" +
               name + "'");
        }
        add(copy.name, copy.width, copy.is_signed, copy.is_real, copy.msb_expr,
            copy.lsb_expr);
        return;
      }
    }
  }

  static size_t NewStep(Machine* machine) {
    machine->steps.emplace_back();
    return machine->steps.size() - 1u;
  }

  static Statement GoTo(const Machine& machine, size_t step) {
    return AssignTo(machine.pc, Number(static_cast<int64_t>(step)));
  }

  Statement StoreAt(const std::string& array, ExprPtr index, ExprPtr value) {
    Statement stmt = AssignTo(array, std::move(value));
    stmt.assign.lhs_index = std::move(index);
    return stmt;
  }

  /// Variables of the routine are elements of the open call.
  void UseStack(const Machine& machine, const Routine& routine, Statement* stmt,
                bool deep) {
    auto use = [&](ExprPtr* slot) {
      ForEachExpr(slot, [&](ExprPtr* expr) {
        if ((*expr)->kind == ExprKind::kIdentifier) {
          auto it = routine.variables.find((*expr)->ident);
          if (it != routine.variables.end()) {
            *expr = Index(Name(it->second.array), Name(machine.sp));
          }
        }
      });
    };
    auto one = [&](Statement* each) {
      for (auto* slot : Slots(each)) {
        if (*slot) {
          use(slot);
        }
      }
      auto it = routine.variables.find(each->assign.lhs);
      if (it != routine.variables.end()) {
        SequentialAssign& assign = each->assign;
        assign.lhs = it->second.array;
        if (assign.lhs_index) {
          assign.lhs_indices.push_back(Name(machine.sp));
          assign.lhs_indices.push_back(std::move(assign.lhs_index));
          assign.lhs_index = nullptr;
        } else {
          assign.lhs_index = Name(machine.sp);
        }
      }
    };
    one(stmt);
    if (deep) {
      for (auto* body : Bodies(stmt)) {
        ForEachStatement(body, one);
      }
    }
  }

  bool CallsInside(const Machine& machine, const Statement& stmt) {
    std::vector<Statement> copy;
    copy.push_back(Copy(stmt));
    bool found = false;
    ForEachStatement(&copy, [&](Statement* each) {
      found = found || (each->kind == StatementKind::kTaskCall &&
                        Member(machine, each->task_name));
      for (auto* slot : Slots(each)) {
        ForEachExpr(slot, [&](ExprPtr* expr) {
          found = found || ((*expr)->kind == ExprKind::kCall &&
                            Member(machine, (*expr)->ident));
        });
      }
    });
    return found;
  }

  bool CallsMember(const Machine& machine, const ExprPtr& expr) {
    if (!expr) {
      return false;
    }
    bool found = false;
    ExprPtr copy = CloneExpr(*expr);
    ForEachExpr(&copy, [&](ExprPtr* part) {
      found = found || ((*part)->kind == ExprKind::kCall &&
                        Member(machine, (*part)->ident));
    });
    return found;
  }

  bool Member(const Machine&, const std::string& name) {
    return !name.empty() && name[0] != '$' && Recursive(name);
  }

  /// Opens a call: the arguments go one element up, then the callee runs, and
  /// the caller goes on in a new step, which is returned.
  size_t OpenCall(Machine* machine, const Routine& caller, size_t step,
                  const std::string& name, std::vector<ExprPtr>* args) {
    const size_t entry = AddRoutine(machine, name).entry;
    const Routine& callee = machine->routines[name];
    auto above = [&]() {
      return Binary('+', Name(machine->sp), Number(1));
    };
    const size_t after = NewStep(machine);
    std::vector<Statement> open;
    for (size_t i = 0; i < callee.args.size() && i < args->size(); ++i) {
      if (callee.dirs[i] != TaskArgDir::kOutput) {
        Statement store =
            StoreAt(callee.args[i], above(), CloneExpr(*(*args)[i]));
        for (auto* slot : {&store.assign.rhs}) {
          ForEachExpr(slot, [&](ExprPtr* expr) {
            if ((*expr)->kind == ExprKind::kIdentifier) {
              auto it = caller.variables.find((*expr)->ident);
              if (it != caller.variables.end()) {
                *expr = Index(Name(it->second.array), Name(machine->sp));
              }
            }
          });
        }
        open.push_back(std::move(store));
      }
    }
    open.push_back(StoreAt(machine->back, above(),
                           Number(static_cast<int64_t>(after))));
    open.push_back(AssignTo(machine->sp, above()));
    open.push_back(GoTo(*machine, entry));
    Statement check;
    check.kind = StatementKind::kIf;
    check.condition = Binary('G', Name(machine->sp),
                             Number(options_.recursion_depth - 1));
    Statement tell;
    tell.kind = StatementKind::kTaskCall;
    tell.task_name = "$display";
    auto text = std::make_unique<Expr>();
    text->kind = ExprKind::kString;
    text->string_value =
        "ERROR: '" + name + "' calls itself more than " +
        std::to_string(options_.recursion_depth) +
        " deep. Run with a larger --recursion-depth.";
    tell.task_args.push_back(std::move(text));
    Statement end;
    end.kind = StatementKind::kTaskCall;
    end.task_name = "$finish";
    check.then_branch.push_back(std::move(tell));
    check.then_branch.push_back(std::move(end));
    check.then_branch.push_back(GoTo(*machine, machine->done));
    check.else_branch = std::move(open);
    machine->steps[step].push_back(std::move(check));
    return after;
  }

  /// Takes the recursive calls out of an expression of `routine`.
  size_t HoistInside(Machine* machine, const std::string& name, size_t step,
                     ExprPtr* slot) {
    if (!*slot) {
      return step;
    }
    const bool choice = (*slot)->kind == ExprKind::kTernary;
    const bool shortcut = (*slot)->kind == ExprKind::kBinary &&
                          ((*slot)->op == 'A' || (*slot)->op == 'O');
    if ((choice && (CallsMember(*machine, (*slot)->then_expr) ||
                    CallsMember(*machine, (*slot)->else_expr))) ||
        (shortcut && CallsMember(*machine, (*slot)->rhs))) {
      // Only what the condition asks for is called; the recursion would never
      // end otherwise.
      ExprPtr& condition = choice ? (*slot)->condition : (*slot)->lhs;
      step = HoistInside(machine, name, step, &condition);
      const std::string kept =
          NewStack("choice", 1, false, false, nullptr, nullptr);
      machine->routines[name].variables[kept] = Variable{kept, false};
      Put(machine, name, step,
          AssignTo(kept, Unary('!', Unary('!', std::move(condition)))));
      condition = Name(kept);
      auto side = [&](ExprPtr* part, int64_t not_when) {
        if (!CallsMember(*machine, *part)) {
          return;
        }
        const size_t yes = NewStep(machine);
        const size_t after = NewStep(machine);
        Statement choose;
        choose.kind = StatementKind::kIf;
        choose.condition = Binary('C', Name(kept), Number(not_when));
        choose.then_branch.push_back(GoTo(*machine, after));
        choose.else_branch.push_back(GoTo(*machine, yes));
        Put(machine, name, step, std::move(choose));
        const size_t end = HoistInside(machine, name, yes, part);
        machine->steps[end].push_back(GoTo(*machine, after));
        step = after;
      };
      if (choice) {
        side(&(*slot)->then_expr, 0);
        side(&(*slot)->else_expr, 1);
      } else {
        side(&(*slot)->rhs, (*slot)->op == 'A' ? 0 : 1);
      }
      return step;
    }
    for (auto* part : Parts(slot->get())) {
      step = HoistInside(machine, name, step, part);
    }
    if ((*slot)->kind != ExprKind::kCall || !Member(*machine, (*slot)->ident)) {
      return step;
    }
    const std::string callee = (*slot)->ident;
    std::vector<ExprPtr> args = std::move((*slot)->call_args);
    AddRoutine(machine, callee);
    step = OpenCall(machine, machine->routines[name], step, callee, &args);
    // The result is still one element up; keep it in this call.
    const Function* func = FindFunction(callee);
    const std::string kept =
        NewStack("kept", func->width, func->is_signed, func->is_real,
                 func->msb_expr, func->lsb_expr);
    machine->routines[name].variables[kept] = Variable{kept, func->is_real};
    machine->steps[step].push_back(
        StoreAt(kept, Name(machine->sp),
                Index(Name(machine->routines[callee].result),
                      Binary('+', Name(machine->sp), Number(1)))));
    *slot = Name(kept);
    return step;
  }

  size_t Build(Machine* machine, const std::string& name, size_t step,
               std::vector<Statement> statements,
               std::unordered_map<std::string, size_t>* labels) {
    for (auto& stmt : statements) {
      step = BuildOne(machine, name, step, std::move(stmt), labels);
    }
    return step;
  }

  void Put(Machine* machine, const std::string& name, size_t step,
           Statement stmt) {
    std::vector<Statement> lowered;
    LowerOne(std::move(stmt), &lowered);
    for (auto& each : lowered) {
      UseStack(*machine, machine->routines[name], &each, true);
      machine->steps[step].push_back(std::move(each));
    }
  }

  size_t BuildOne(Machine* machine, const std::string& name, size_t step,
                  Statement stmt,
                  std::unordered_map<std::string, size_t>* labels) {
    const bool leaves =
        stmt.kind == StatementKind::kDisable &&
        (labels->count(stmt.disable_target) > 0 || stmt.disable_target == name);
    if (leaves) {
      const size_t to = stmt.disable_target == name
                            ? machine->routines[name].exit
                            : (*labels)[stmt.disable_target];
      machine->steps[step].push_back(GoTo(*machine, to));
      return NewStep(machine);  // never reached
    }
    bool jumps = false;
    {
      std::vector<Statement> copy;
      copy.push_back(Copy(stmt));
      ForEachStatement(&copy, [&](Statement* each) {
        jumps = jumps || (each->kind == StatementKind::kDisable &&
                          (labels->count(each->disable_target) > 0 ||
                           each->disable_target == name));
      });
    }
    if (!jumps && !CallsInside(*machine, stmt)) {
      Put(machine, name, step, std::move(stmt));
      return step;
    }
    auto branch = [&](size_t from, ExprPtr condition, size_t yes, size_t no) {
      Statement choose;
      choose.kind = StatementKind::kIf;
      choose.condition = std::move(condition);
      choose.then_branch.push_back(GoTo(*machine, yes));
      choose.else_branch.push_back(GoTo(*machine, no));
      Put(machine, name, from, std::move(choose));
    };
    switch (stmt.kind) {
      case StatementKind::kBlock: {
        if (stmt.block_label.empty()) {
          return Build(machine, name, step, std::move(stmt.block), labels);
        }
        const size_t after = NewStep(machine);
        auto inner = *labels;
        inner[stmt.block_label] = after;
        const size_t end =
            Build(machine, name, step, std::move(stmt.block), &inner);
        machine->steps[end].push_back(GoTo(*machine, after));
        return after;
      }
      case StatementKind::kIf: {
        step = HoistInside(machine, name, step, &stmt.condition);
        const size_t yes = NewStep(machine);
        const size_t no = NewStep(machine);
        const size_t after = NewStep(machine);
        branch(step, std::move(stmt.condition), yes, no);
        size_t end =
            Build(machine, name, yes, std::move(stmt.then_branch), labels);
        machine->steps[end].push_back(GoTo(*machine, after));
        end = Build(machine, name, no, std::move(stmt.else_branch), labels);
        machine->steps[end].push_back(GoTo(*machine, after));
        return after;
      }
      case StatementKind::kCase: {
        step = HoistInside(machine, name, step, &stmt.case_expr);
        const size_t after = NewStep(machine);
        Statement choose;
        choose.kind = StatementKind::kCase;
        choose.case_kind = stmt.case_kind;
        choose.case_expr = std::move(stmt.case_expr);
        for (auto& item : stmt.case_items) {
          const size_t here = NewStep(machine);
          CaseItem to;
          to.labels = std::move(item.labels);
          to.body.push_back(GoTo(*machine, here));
          choose.case_items.push_back(std::move(to));
          const size_t end =
              Build(machine, name, here, std::move(item.body), labels);
          machine->steps[end].push_back(GoTo(*machine, after));
        }
        const size_t here = NewStep(machine);
        choose.default_branch.push_back(GoTo(*machine, here));
        const size_t end =
            Build(machine, name, here, std::move(stmt.default_branch), labels);
        machine->steps[end].push_back(GoTo(*machine, after));
        Put(machine, name, step, std::move(choose));
        return after;
      }
      case StatementKind::kFor: {
        step = BuildOne(machine, name, step,
                        AssignTo(stmt.for_init_lhs,
                                 std::move(stmt.for_init_rhs)),
                        labels);
        Statement loop;
        loop.kind = StatementKind::kWhile;
        loop.while_condition = std::move(stmt.for_condition);
        loop.while_body = std::move(stmt.for_body);
        loop.while_body.push_back(
            AssignTo(stmt.for_step_lhs, std::move(stmt.for_step_rhs)));
        return BuildLoop(machine, name, step, std::move(loop), labels);
      }
      case StatementKind::kWhile:
        return BuildLoop(machine, name, step, std::move(stmt), labels);
      case StatementKind::kForever: {
        Statement loop;
        loop.kind = StatementKind::kWhile;
        loop.while_condition = Number(1);
        loop.while_body = std::move(stmt.forever_body);
        return BuildLoop(machine, name, step, std::move(loop), labels);
      }
      case StatementKind::kRepeat: {
        const std::string left = NewStack("left", 32, true, false, nullptr,
                                          nullptr);
        machine->routines[name].variables[left] = Variable{left, false};
        step = BuildOne(machine, name, step,
                        AssignTo(left, std::move(stmt.repeat_count)), labels);
        Statement loop;
        loop.kind = StatementKind::kWhile;
        loop.while_condition = Binary('>', Name(left), Number(0));
        loop.while_body = std::move(stmt.repeat_body);
        loop.while_body.push_back(
            AssignTo(left, Binary('-', Name(left), Number(1))));
        return BuildLoop(machine, name, step, std::move(loop), labels);
      }
      case StatementKind::kDelay:
      case StatementKind::kEventControl:
      case StatementKind::kWait: {
        std::vector<Statement> rest;
        for (auto* body :
             {&stmt.delay_body, &stmt.event_body, &stmt.wait_body}) {
          for (auto& each : *body) {
            rest.push_back(std::move(each));
          }
          body->clear();
        }
        step = HoistInside(machine, name, step, &stmt.delay);
        Put(machine, name, step, std::move(stmt));
        return Build(machine, name, step, std::move(rest), labels);
      }
      case StatementKind::kTaskCall:
        if (Member(*machine, stmt.task_name)) {
          AddRoutine(machine, stmt.task_name);
          for (size_t i = 0; i < stmt.task_args.size(); ++i) {
            step = HoistInside(machine, name, step, &stmt.task_args[i]);
          }
          step = OpenCall(machine, machine->routines[name], step,
                          stmt.task_name, &stmt.task_args);
          const Routine& callee = machine->routines[stmt.task_name];
          for (size_t i = 0; i < callee.args.size(); ++i) {
            if (callee.dirs[i] != TaskArgDir::kInput) {
              std::vector<Statement> store;
              Store(*stmt.task_args[i],
                    Index(Name(callee.args[i]),
                          Binary('+', Name(machine->sp), Number(1))),
                    &store);
              for (auto& each : store) {
                UseStack(*machine, machine->routines[name], &each, true);
                machine->steps[step].push_back(std::move(each));
              }
            }
          }
          return step;
        }
        [[fallthrough]];
      default:
        for (auto* slot : Slots(&stmt)) {
          step = HoistInside(machine, name, step, slot);
        }
        Put(machine, name, step, std::move(stmt));
        return step;
    }
  }

  size_t BuildLoop(Machine* machine, const std::string& name, size_t step,
                   Statement loop,
                   std::unordered_map<std::string, size_t>* labels) {
    const size_t head = NewStep(machine);
    const size_t body = NewStep(machine);
    const size_t after = NewStep(machine);
    machine->steps[step].push_back(GoTo(*machine, head));
    const size_t test =
        HoistInside(machine, name, head, &loop.while_condition);
    Statement choose;
    choose.kind = StatementKind::kIf;
    choose.condition = std::move(loop.while_condition);
    choose.then_branch.push_back(GoTo(*machine, body));
    choose.else_branch.push_back(GoTo(*machine, after));
    Put(machine, name, test, std::move(choose));
    const size_t end =
        Build(machine, name, body, std::move(loop.while_body), labels);
    machine->steps[end].push_back(GoTo(*machine, head));
    return after;
  }

  /// A task or function that calls itself runs on a stack of its own:
  /// "while (pc is not at the end) case (pc) ...". Returns the net with the
  /// result of a function.
  std::string RunMachine(const std::string& name, const std::string&,
                         const Module&, std::vector<ExprPtr>* args,
                         std::vector<Statement>* out) {
    if (std::count(machines_.begin(), machines_.end(), name) > 0) {
      Fail("'" + name + "' calls itself inside of a fork");
      return NewNet("none", 32, false, false, nullptr, nullptr);
    }
    machines_.push_back(name);
    const std::string result = BuildMachine(name, args, out);
    machines_.pop_back();
    return result;
  }

  std::string BuildMachine(const std::string& name, std::vector<ExprPtr>* args,
                           std::vector<Statement>* out) {
    Machine machine;
    machine.pc = NewNet("pc", 32, true, false, nullptr, nullptr);
    machine.sp = NewNet("sp", 32, true, false, nullptr, nullptr);
    machine.back = NewStack("back", 32, true, false, nullptr, nullptr);
    machine.done = NewStep(&machine);
    const size_t entry = AddRoutine(&machine, name).entry;
    while (!machine.open.empty()) {
      const std::string next = machine.open.back();
      machine.open.pop_back();
      Routine& routine = machine.routines[next];
      if (routine.built) {
        continue;
      }
      routine.built = true;
      std::vector<Statement> body = std::move(routine.body);
      const size_t first = routine.entry;
      const size_t last = routine.exit;
      for (const auto& variable : routine.variables) {
        const bool given =
            std::count(routine.args.begin(), routine.args.end(),
                       variable.second.array) > 0;
        if (!given && !variable.second.is_real) {
          machine.steps[first].push_back(StoreAt(
              variable.second.array, Name(machine.sp), Unknown()));
        }
      }
      std::unordered_map<std::string, size_t> labels;
      const size_t end = Build(&machine, next, first, std::move(body), &labels);
      if (end != last) {
        machine.steps[end].push_back(GoTo(machine, last));
      }
      machine.steps[last].push_back(
          AssignTo(machine.pc, Index(Name(machine.back), Name(machine.sp))));
      machine.steps[last].push_back(AssignTo(
          machine.sp, Binary('-', Name(machine.sp), Number(1))));
    }
    std::vector<Statement> run;
    const Routine& root = machine.routines[name];
    run.push_back(AssignTo(machine.sp, Number(0)));
    for (size_t i = 0; i < root.args.size() && i < args->size(); ++i) {
      if (root.dirs[i] != TaskArgDir::kOutput) {
        run.push_back(StoreAt(root.args[i], Number(0), CloneExpr(*(*args)[i])));
      }
    }
    run.push_back(StoreAt(machine.back, Number(0),
                          Number(static_cast<int64_t>(machine.done))));
    run.push_back(GoTo(machine, entry));
    Statement loop;
    loop.kind = StatementKind::kWhile;
    loop.while_condition =
        Binary('N', Name(machine.pc), Number(static_cast<int64_t>(machine.done)));
    Statement choose;
    choose.kind = StatementKind::kCase;
    choose.case_expr = Name(machine.pc);
    for (size_t i = 0; i < machine.steps.size(); ++i) {
      if (i == machine.done) {
        continue;
      }
      CaseItem item;
      item.labels.push_back(Number(static_cast<int64_t>(i)));
      item.body = std::move(machine.steps[i]);
      if (item.body.empty()) {
        item.body.push_back(GoTo(machine, machine.done));
      }
      choose.case_items.push_back(std::move(item));
    }
    loop.while_body.push_back(std::move(choose));
    run.push_back(std::move(loop));
    std::string result;
    if (const Function* func = FindFunction(name)) {
      result = NewNet(name, func->width, func->is_signed, func->is_real,
                      func->msb_expr, func->lsb_expr);
      run.push_back(AssignTo(result, Index(Name(root.result), Number(0))));
    } else {
      for (size_t i = 0; i < root.args.size() && i < args->size(); ++i) {
        if (root.dirs[i] != TaskArgDir::kInput) {
          Store(*(*args)[i], Index(Name(root.args[i]), Number(0)), &run);
        }
      }
    }
    out->push_back(Block(std::move(run), name));
    return result;
  }

  Program* program_;
  Module* module_;
  LowerOptions options_;
  Values values_;
  bool real_loops_ = false;
  std::unordered_map<std::string, std::string> watched_;  ///< "f.x": a net.
  std::vector<std::string> machines_;  ///< Recursions that are being built.
  int fresh_ = 0;
  std::unordered_map<std::string, bool> has_to_run_;
  std::unordered_map<std::string, bool> recursive_;
  std::vector<std::string> open_;
  std::vector<AlwaysBlock> new_blocks_;
};

/// See DropUnread().
class Pruner {
 public:
  explicit Pruner(Module* flat) : flat_(flat) {
    for (const auto& port : flat->ports) {
      ports_.insert(port.name);
    }
    for (const auto& net : flat->nets) {
      nets_.emplace(net.name, &net);
    }
    for (auto& block : flat->always_blocks) {
      ForEachStatement(&block.statements, [&](Statement* stmt) {
        for (const auto* name : {&stmt->force_target, &stmt->release_target}) {
          fixed_.insert(*name);
        }
        for (const auto* name :
             {&stmt->assign.lhs, &stmt->for_init_lhs, &stmt->for_step_lhs}) {
          written_.insert(*name);
        }
      });
    }
    for (const auto& sw : flat->switches) {
      fixed_.insert(sw.a);
      fixed_.insert(sw.b);
    }
  }

  void Run() {
    JoinAliases();
    while (SpreadConstants()) {
    }
    Mark();
    Sweep();
  }

 private:
  /// "assign u__clk = clk;" and no other driver: u__clk is another name.
  void JoinAliases() {
    std::unordered_map<std::string, int> drivers;
    for (const auto& assign : flat_->assigns) {
      ++drivers[assign.lhs];
    }
    Names alias;
    for (const auto& assign : flat_->assigns) {
      if (!assign.rhs || assign.rhs->kind != ExprKind::kIdentifier ||
          assign.lhs_has_range || !assign.lhs_elements.empty() ||
          assign.has_strength || assign.is_mos || assign.delay ||
          drivers[assign.lhs] != 1 || !IsPlain(assign.lhs) ||
          !IsSame(assign.lhs, assign.rhs->ident) ||
          SeesStart(assign.lhs, assign.rhs->ident)) {
        continue;
      }
      alias[assign.lhs] = assign.rhs->ident;
    }
    // A chain ends at its first name; a circle stays as it is.
    for (auto& entry : alias) {
      std::string name = entry.second;
      size_t steps = 0;
      for (auto it = alias.find(name);
           it != alias.end() && steps <= alias.size();
           it = alias.find(name), ++steps) {
        name = it->second;
      }
      if (steps > alias.size()) {
        return;
      }
      entry.second = name;
    }
    if (alias.empty()) {
      return;
    }
    ForEachSlot(flat_, [&](ExprPtr* slot) {
      ForEachExpr(slot, [&](ExprPtr* expr) {
        if ((*expr)->kind == ExprKind::kIdentifier) {
          auto it = alias.find((*expr)->ident);
          if (it != alias.end()) {
            (*expr)->ident = it->second;
          }
        }
      });
    });
    for (auto& block : flat_->always_blocks) {
      auto it = alias.find(block.clock);
      if (it != alias.end()) {
        block.clock = it->second;
      }
    }
    auto& assigns = flat_->assigns;
    assigns.erase(std::remove_if(assigns.begin(), assigns.end(),
                                 [&](const Assign& assign) {
                                   return alias.count(assign.lhs) > 0;
                                 }),
                  assigns.end());
    RemoveNets([&](const Net& net) { return alias.count(net.name) > 0; });
  }

  /// A wire follows its source a moment later. At time 0 that decides whether a
  /// process that waits for the wire already does so when the value comes.
  bool SeesStart(const std::string& wire, const std::string& source) {
    if (events_.empty()) {
      auto note = [&](ExprPtr* slot, EventEdgeKind edge) {
        ForEachExpr(slot, [&](ExprPtr* expr) {
          if ((*expr)->kind == ExprKind::kIdentifier) {
            events_[(*expr)->ident].insert(edge);
          }
        });
      };
      for (auto& block : flat_->always_blocks) {
        if (!block.clock.empty()) {
          events_[block.clock].insert(block.edge == EdgeKind::kPosedge
                                          ? EventEdgeKind::kPosedge
                                          : EventEdgeKind::kNegedge);
        }
        ForEachStatement(&block.statements, [&](Statement* stmt) {
          note(&stmt->event_expr, stmt->event_edge);
          for (auto& item : stmt->event_items) {
            note(&item.expr, item.edge);
          }
        });
        if (block.edge == EdgeKind::kInitial) {
          AtStart(block.statements);
        }
      }
      events_[""];
    }
    auto it = events_.find(wire);
    if (it == events_.end()) {
      return false;
    }
    if (it->second.count(EventEdgeKind::kAny) > 0) {
      return true;
    }
    // x to 0 is a falling edge and x to 1 a rising one.
    auto start = start_.find(source);
    const int values = start == start_.end() ? 0 : start->second;
    return (it->second.count(EventEdgeKind::kPosedge) > 0 && (values & 2)) ||
           (it->second.count(EventEdgeKind::kNegedge) > 0 && (values & 1));
  }

  /// What a process assigns before it waits: 1 for a zero, 2 for a one, 3 for
  /// what nobody knows. False: here it waits.
  bool AtStart(const std::vector<Statement>& statements) {
    for (const auto& stmt : statements) {
      switch (stmt.kind) {
        case StatementKind::kAssign: {
          const bool plain = !stmt.assign.lhs_index && !stmt.assign.lhs_has_range;
          start_[stmt.assign.lhs] |=
              !IsKnown(stmt.assign.rhs) || !plain ? 3
              : (stmt.assign.rhs->value_bits & 1u) != 0u ? 2
                                                         : 1;
          break;
        }
        case StatementKind::kIf:
          if (!AtStart(stmt.then_branch) || !AtStart(stmt.else_branch)) {
            return false;
          }
          break;
        case StatementKind::kBlock:
          if (!AtStart(stmt.block)) {
            return false;
          }
          break;
        case StatementKind::kCase:
          for (const auto& item : stmt.case_items) {
            AtStart(item.body);
          }
          AtStart(stmt.default_branch);
          break;
        case StatementKind::kFor:
          AtStart(stmt.for_body);
          break;
        case StatementKind::kWhile:
          AtStart(stmt.while_body);
          break;
        case StatementKind::kRepeat:
          AtStart(stmt.repeat_body);
          break;
        case StatementKind::kFork:
          for (const auto& branch : stmt.fork_branches) {
            if (branch.kind == StatementKind::kBlock) {
              AtStart(branch.block);
            }
          }
          break;
        case StatementKind::kTaskCall:
          break;
        case StatementKind::kForever:
          AtStart(stmt.forever_body);
          return false;
        default:
          return false;
      }
    }
    return true;
  }

  /// A wire with nothing but one driver.
  bool IsPlain(const std::string& name) const {
    auto it = nets_.find(name);
    return it != nets_.end() && ports_.count(name) == 0 &&
           fixed_.count(name) == 0 && written_.count(name) == 0 &&
           it->second->type == NetType::kWire && !it->second->is_real &&
           it->second->array_size == 0 && !it->second->delay;
  }

  bool IsSame(const std::string& wire, const std::string& source) const {
    const Net& a = *nets_.at(wire);
    auto it = nets_.find(source);
    if (it != nets_.end()) {
      const Net& b = *it->second;
      return b.width == a.width && b.is_signed == a.is_signed && !b.is_real &&
             b.array_size == 0 && fixed_.count(source) == 0 &&
             b.type != NetType::kTrireg;
    }
    for (const auto& port : flat_->ports) {
      if (port.name == source) {
        return port.width == a.width && port.is_signed == a.is_signed &&
               !port.is_real;
      }
    }
    return false;
  }

  template <typename Test>
  void RemoveNets(const Test& test) {
    auto& nets = flat_->nets;
    nets.erase(std::remove_if(nets.begin(), nets.end(), test), nets.end());
    nets_.clear();
    for (const auto& net : nets) {
      nets_.emplace(net.name, &net);
    }
  }

  static bool Calls(ExprPtr* slot) {
    bool found = false;
    ForEachExpr(slot, [&](ExprPtr* expr) {
      found = found || (*expr)->kind == ExprKind::kCall;
    });
    return found;
  }

  static bool IsKnown(const ExprPtr& expr) {
    return expr && expr->kind == ExprKind::kNumber && !expr->is_real_literal &&
           (expr->x_bits | expr->z_bits) == 0u &&
           (!expr->has_width || expr->number_width <= 64);
  }

  static ExprPtr Bit(bool value) {
    ExprPtr bit = Number(value ? 1 : 0);
    bit->number_width = 1;
    bit->has_base = true;
    bit->is_signed = false;
    return bit;
  }

  /// 0 && a, 1 || a, !0: the rest is up to Apple's compiler.
  static void Fold(ExprPtr* slot) {
    ForEachExpr(slot, [&](ExprPtr* expr) {
      Expr& node = **expr;
      if (node.kind == ExprKind::kBinary && (node.op == 'A' || node.op == 'O')) {
        const bool decides = node.op == 'O';  // 1 decides an ||, 0 an &&
        for (const auto* side : {&node.lhs, &node.rhs}) {
          if (IsKnown(*side) && ((*side)->value_bits != 0u) == decides) {
            *expr = Bit(decides);
            return;
          }
        }
        if (IsKnown(node.lhs) && IsKnown(node.rhs)) {
          *expr = Bit(!decides);
        }
      } else if (node.kind == ExprKind::kUnary && node.unary_op == '!' &&
                 IsKnown(node.operand)) {
        *expr = Bit(node.operand->value_bits == 0u);
      }
    });
  }

  static void FoldIfs(std::vector<Statement>* statements) {
    std::vector<Statement> out;
    for (auto& stmt : *statements) {
      for (auto* body : Bodies(&stmt)) {
        FoldIfs(body);
      }
      if (stmt.kind == StatementKind::kIf && IsKnown(stmt.condition)) {
        auto& taken = stmt.condition->value_bits != 0u ? stmt.then_branch
                                                       : stmt.else_branch;
        for (auto& each : taken) {
          out.push_back(std::move(each));
        }
        continue;
      }
      out.push_back(std::move(stmt));
    }
    *statements = std::move(out);
  }

  /// "assign irq = 0;": the number itself takes the place of the wire.
  bool SpreadConstants() {
    std::unordered_map<std::string, int> drivers;
    for (const auto& assign : flat_->assigns) {
      ++drivers[assign.lhs];
    }
    std::unordered_set<std::string> bases;  // "irq[i]": both stay names
    ForEachSlot(flat_, [&](ExprPtr* slot) {
      ForEachExpr(slot, [&](ExprPtr* expr) {
        if ((*expr)->base && (*expr)->base->kind == ExprKind::kIdentifier) {
          bases.insert((*expr)->base->ident);
        }
        // An index beyond the end is x; the generators ask that at run time.
        for (auto* part :
             {&(*expr)->index, &(*expr)->msb_expr, &(*expr)->lsb_expr}) {
          ForEachExpr(part, [&](ExprPtr* inner) {
            if ((*inner)->kind == ExprKind::kIdentifier) {
              bases.insert((*inner)->ident);
            }
          });
        }
      });
    });
    std::unordered_map<std::string, const Expr*> values;
    for (auto& assign : flat_->assigns) {
      Fold(&assign.rhs);
      if (IsKnown(assign.rhs) && !assign.lhs_has_range &&
          assign.lhs_elements.empty() && !assign.has_strength &&
          !assign.is_mos && drivers[assign.lhs] == 1 && IsPlain(assign.lhs) &&
          bases.count(assign.lhs) == 0 && nets_.at(assign.lhs)->width <= 64) {
        values[assign.lhs] = assign.rhs.get();
      }
    }
    std::unordered_map<std::string, ExprPtr> numbers;
    for (const auto& value : values) {
      const Net& net = *nets_.at(value.first);
      ExprPtr number = CloneExpr(*value.second);
      const uint64_t mask =
          net.width >= 64 ? ~0ull : (1ull << net.width) - 1u;
      const int from = number->has_width ? number->number_width : 64;
      if (number->is_signed && from < 64 && from < net.width &&
          ((number->value_bits >> (from - 1)) & 1u) != 0u) {
        number->value_bits |= ~((1ull << from) - 1u);
      }
      number->value_bits &= mask;
      number->number = number->value_bits;
      number->number_width = net.width;
      number->has_width = true;
      number->has_base = true;
      number->is_unsized = false;
      number->is_signed = net.is_signed;
      numbers[value.first] = std::move(number);
    }
    ForEachSlot(flat_, [&](ExprPtr* slot) { Spread(slot, numbers); });
    bool changed = !numbers.empty();
    for (auto& block : flat_->always_blocks) {
      if (numbers.count(block.clock) > 0) {
        changed = false;  // a clock that stands still keeps its wire
        numbers.erase(block.clock);
      }
      ForEachStatement(&block.statements, [&](Statement* stmt) {
        for (auto* slot : Slots(stmt)) {
          Fold(slot);
        }
      });
      FoldIfs(&block.statements);
    }
    auto& assigns = flat_->assigns;
    assigns.erase(std::remove_if(assigns.begin(), assigns.end(),
                                 [&](const Assign& assign) {
                                   return numbers.count(assign.lhs) > 0;
                                 }),
                  assigns.end());
    RemoveNets([&](const Net& net) { return numbers.count(net.name) > 0; });
    return changed;
  }

  /// Not where a name has to be one: "irq[i]" and events.
  void Spread(ExprPtr* slot,
              const std::unordered_map<std::string, ExprPtr>& numbers) {
    Expr& node = **slot;
    if (node.kind == ExprKind::kIdentifier) {
      auto it = numbers.find(node.ident);
      if (it != numbers.end()) {
        *slot = CloneExpr(*it->second);
      }
      return;
    }
    for (auto* part : Parts(&node)) {
      Spread(part, numbers);
    }
  }

  /// Whatever leads to something that can be seen: output, files, waiting.
  void Mark() {
    std::unordered_map<std::string, std::vector<std::string>> needs;
    std::vector<std::string> open;
    auto names = [](ExprPtr* slot, std::vector<std::string>* out) {
      ForEachExpr(slot, [&](ExprPtr* expr) {
        if ((*expr)->kind == ExprKind::kIdentifier) {
          out->push_back((*expr)->ident);
        }
      });
    };
    for (const auto& name : ports_) {
      open.push_back(name);
    }
    for (const auto& name : fixed_) {
      open.push_back(name);
    }
    for (auto& assign : flat_->assigns) {
      names(&assign.rhs, &needs[assign.lhs]);
    }
    for (auto& sw : flat_->switches) {
      names(&sw.control, &open);
      names(&sw.control_n, &open);
    }
    std::function<void(std::vector<Statement>*, std::vector<std::string>*)>
        walk = [&](std::vector<Statement>* statements,
                   std::vector<std::string>* around) {
          for (auto& stmt : *statements) {
            if (stmt.kind == StatementKind::kAssign && !Stays(&stmt)) {
              auto& need = needs[stmt.assign.lhs];
              for (auto* slot : Slots(&stmt)) {
                names(slot, &need);
              }
              need.insert(need.end(), around->begin(), around->end());
              continue;
            }
            const size_t outer = around->size();
            if (stmt.kind == StatementKind::kIf ||
                stmt.kind == StatementKind::kCase) {
              for (auto* slot : Slots(&stmt)) {
                names(slot, around);
                if (Calls(slot)) {
                  names(slot, &open);
                }
              }
            } else if (stmt.kind != StatementKind::kBlock) {
              for (auto* slot : Slots(&stmt)) {
                names(slot, &open);
              }
              for (const auto* name :
                   {&stmt.assign.lhs, &stmt.for_init_lhs, &stmt.for_step_lhs}) {
                open.push_back(*name);
              }
              open.insert(open.end(), around->begin(), around->end());
            }
            for (auto* body : Bodies(&stmt)) {
              walk(body, around);
            }
            around->resize(outer);
          }
        };
    for (auto& block : flat_->always_blocks) {
      std::vector<std::string> around = {block.clock};
      walk(&block.statements, &around);
    }
    while (!open.empty()) {
      const std::string name = std::move(open.back());
      open.pop_back();
      if (!live_.insert(name).second) {
        continue;
      }
      auto it = needs.find(name);
      if (it != needs.end()) {
        open.insert(open.end(), it->second.begin(), it->second.end());
      }
    }
  }

  /// An assignment that does more than give a value.
  static bool Stays(Statement* stmt) {
    return (stmt->assign.delay && !stmt->assign.nonblocking) ||
           Calls(&stmt->assign.rhs);
  }

  void Sweep() {
    std::unordered_set<std::string> dead;
    for (const auto& net : flat_->nets) {
      if (live_.count(net.name) == 0) {
        dead.insert(net.name);
      }
    }
    auto& assigns = flat_->assigns;
    assigns.erase(std::remove_if(assigns.begin(), assigns.end(),
                                 [&](const Assign& assign) {
                                   return dead.count(assign.lhs) > 0;
                                 }),
                  assigns.end());
    for (auto& block : flat_->always_blocks) {
      Clean(&block.statements, dead);
    }
    auto& blocks = flat_->always_blocks;
    blocks.erase(std::remove_if(blocks.begin(), blocks.end(),
                                [](const AlwaysBlock& block) {
                                  return block.statements.empty();
                                }),
                 blocks.end());
    RemoveNets([&](const Net& net) { return dead.count(net.name) > 0; });
  }

  static void Clean(std::vector<Statement>* statements,
                    const std::unordered_set<std::string>& dead) {
    std::vector<Statement> left;
    for (auto& stmt : *statements) {
      if (stmt.kind == StatementKind::kAssign &&
          dead.count(stmt.assign.lhs) > 0) {
        continue;
      }
      for (auto* body : Bodies(&stmt)) {
        Clean(body, dead);
      }
      const bool nothing =
          (stmt.kind == StatementKind::kIf && stmt.then_branch.empty() &&
           stmt.else_branch.empty() && !Calls(&stmt.condition)) ||
          (stmt.kind == StatementKind::kBlock && stmt.block.empty()) ||
          (stmt.kind == StatementKind::kCase && stmt.default_branch.empty() &&
           !Calls(&stmt.case_expr) &&
           std::all_of(stmt.case_items.begin(), stmt.case_items.end(),
                       [](const CaseItem& item) { return item.body.empty(); }));
      if (!nothing) {
        left.push_back(std::move(stmt));
      }
    }
    *statements = std::move(left);
  }

  Module* flat_;
  std::unordered_set<std::string> ports_;
  std::unordered_set<std::string> fixed_;    ///< Forced, or at a switch.
  std::unordered_set<std::string> written_;  ///< By a process.
  std::unordered_map<std::string, const Net*> nets_;
  std::unordered_set<std::string> live_;
  std::unordered_map<std::string, std::set<EventEdgeKind>> events_;
  std::unordered_map<std::string, int> start_;
};

}  // namespace

void LowerProgram(Program* program, const LowerOptions& options) {
  for (auto& module : program->modules) {
    SpellOutEvents(&module);
    Ranges(&module).Run();
    Leaves(&module).Run();
    Follows(&module).Run();
  }
  // Calls into another instance need the tasks of its module, so they go last.
  std::vector<std::vector<Task>> tasks;
  for (auto& module : program->modules) {
    std::vector<Task> kept;
    for (const auto& task : module.tasks) {
      Task copy;
      copy.name = task.name;
      copy.args = task.args;
      copy.is_automatic = task.is_automatic;
      copy.nets = task.nets;
      copy.body = CopyAll(task.body);
      kept.push_back(std::move(copy));
    }
    Calls(program, &module, options).Run();
    module.tasks = std::move(kept);
    Aborts(&module).Run();
  }
  for (auto& module : program->modules) {
    module.tasks.clear();
  }
}

void DropUnread(Module* flat) {
  if (flat->timing_checks.empty() && flat->specify_paths.empty() &&
      flat->functions.empty() && flat->tasks.empty()) {
    SpellOutEvents(flat);  // "@* a = b;" waits for b even if a goes
    Pruner(flat).Run();
  }
}

}  // namespace gpga
