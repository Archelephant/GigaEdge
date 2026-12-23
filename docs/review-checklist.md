# Review checklist (Doxygen/contract gate)

Use this checklist before marking implementation tasks complete. Every item must be
checked for project-owned code (not vendored third-party code).

## Class/function contract documentation

- [ ] Every class/struct has a Doxygen `@brief` describing its purpose.
- [ ] Ownership and lifetime are documented (who allocates/frees, RAII, non-owning refs).
- [ ] Thread-safety is documented (`thread-safe`, `not thread-safe`, or synchronization rule).
- [ ] Inputs/preconditions are documented (`@param`, valid ranges, null/empty behavior).
- [ ] Outputs/postconditions are documented (`@return`, side effects on outputs).
- [ ] Error behavior is documented (exceptions, error codes, abort/exit conditions).
- [ ] External side effects are documented (filesystem, network, audio device, process state).

## Quality gates

- [ ] Doxygen runs with `WARN_IF_UNDOCUMENTED=YES` and `WARN_AS_ERROR=YES` and passes.
- [ ] New public symbol has at least one test or a documented manual-check reason.
- [ ] No new dependency added without `docs/dependencies.md` entry (version/commit, license, purpose, justification).
- [ ] No dead code / unreachable call surface introduced (or justified).

## Logging/safety-sensitive code (when applicable)

- [ ] Exact prompt/response capture is byte-identical to model input/output.
- [ ] No secrets/tokens/credentials/audio bytes in logs.
- [ ] Malformed input has bounded, tested behavior (no hang/crash/UB).
