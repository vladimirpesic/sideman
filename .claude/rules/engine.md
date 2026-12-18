---
paths:
  - "engine/**"
---
# Engine rules

- Every request path is canonicalised (symlinks resolved) and must stay inside an allowed root: cache, app-data takes/ or exports/;
  otherwise 400 path_outside_allowed. Outputs go only to the cache or beside an input take.
- All jobs are cancellable; long loops poll the cancel flag; acestep.cpp cancel callbacks are always wired.
- Every model file is verified by SHA-256 from the manifest before use; the engine refuses an incomplete manifest.
- Errors: `Result<T>` types, codes + plain-language messages; no exceptions across module boundaries.
- Request/response shapes must match engine/src/http/schemas/*.json (validated in tests).
