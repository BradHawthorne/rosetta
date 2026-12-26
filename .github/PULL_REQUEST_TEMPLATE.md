## Summary

What does this change do, and why?

## Checklist

- [ ] `ctest --test-dir build --output-on-failure` passes, and no ratchet was lowered.
- [ ] `python3 scripts/check_provenance.py --root .` passes.
- [ ] `python3 scripts/check_public_hygiene.py --root .` passes.
- [ ] `python3 scripts/check_docs_index.py --root .` and `python3 scripts/check_agent_docs_pair.py --root .` pass.
- [ ] No vendor source, comments or manual text was copied in. Compatibility files are Rosetta's own wording (see `NOTICE.md` and `docs/legal/ORCA_MPW_APW_IP_AUDIT.md`).
- [ ] No disk images, credentials, or local machine paths are included.
- [ ] Documentation is updated in the same change when behaviour changed.

## Validation

<!-- Commands run, and which oracle gates skipped because licensed inputs were absent. -->
