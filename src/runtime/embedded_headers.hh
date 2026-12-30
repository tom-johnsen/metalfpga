#pragma once

namespace gpga {

/// A Metal header (or source) that is part of the program.
struct EmbeddedHeader {
  const char* name;
  const char* text;
};

/// Ends with an entry without a name.
extern const EmbeddedHeader kEmbeddedHeaders[];

}  // namespace gpga
