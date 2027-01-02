## Summary

What changed and why?

## Related issue

Fixes #

## Testing

- [ ] Built with CMake (`cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel`)
- [ ] Ran smoke checks (`--version`, `--help`, `--list-filters`, `--list-themes`)
- [ ] Manually tested the affected screens in a Kitty-compatible terminal
- [ ] Tested terminal resize/font zoom if UI changed

## Checklist

- [ ] Scope is focused on the linked issue
- [ ] README/help updated if behavior, controls, or flags changed
- [ ] `AI_DISCLAIMER.md` is untouched
- [ ] New files follow lowercase `snake_case` naming
- [ ] No unrelated refactors or formatting churn
