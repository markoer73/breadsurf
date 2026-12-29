# Contributing to BreadSurf 64/128

Thank you for helping improve BreadSurf 64/128!

## Current Contribution Scope (Wave 0)

During the initial Wave 0 release, BreadSurf is in a **feature freeze** until `c64ermu` v1 ships so maintenance stays focused and reliable:

- **Accepted PRs:** Bug fixes, real-hardware compatibility fixes (C64/C64C/C128/C128D/Ultimate 64/NIC/router edge cases), documentation typos, and build/packaging fixes.
- **Feature ideas, setup Q&A & hardware clips:** Please post these in [GitHub Discussions](https://github.com/markoer73/breadsurf/discussions) instead of opening pull requests or issues.
- **Host-side proxy daemon:** Please open proxy PRs and issues in [markoer73/retro-net-proxy](https://github.com/markoer73/retro-net-proxy).

## Clean-Room & Licensing Requirements (Mandatory)

Every pull request must be **100% original work** compatible with the **Apache License 2.0**:

- Existing `uIP`/Contiki-derived network stack files retain their **BSD 3-Clause** notices. All new BreadSurf code is licensed under **Apache 2.0**.
- **Zero copyleft code:** Do **not** submit GPL, LGPL, or AGPL code (including VICE source code or patches).
- **Zero copyrighted ROMs:** Do **not** include copyrighted Commodore KERNAL, BASIC, or drive ROM bytes, disassemblies, or derived tables.

## Developer Certificate of Origin (DCO 1.1)

By contributing, you certify that you have the right to submit your work under the project's license by signing off every commit with `git commit -s`, which appends:

```text
Signed-off-by: Your Name <your.email@example.com>
```

### DCO 1.1 Text

> By making a contribution to this project, I certify that:
>
> (a) The contribution was created in whole or in part by me and I have the right to submit it under the open source license indicated in the file; or
>
> (b) The contribution is based upon previous work that, to the best of my knowledge, is covered under an appropriate open source license and I have the right under that license to submit that work with modifications, whether created in whole or in part by me, under the same open source license (unless I am permitted to submit under a different license), as indicated in the file; or
>
> (c) The contribution was provided directly to me by some other person who certified (a), (b) or (c) and I have not modified it.
>
> (d) I understand and agree that this project and the contribution are public and that a record of the contribution (including all personal information I submit with it, including my signature) is maintained indefinitely and may be redistributed consistent with this project or the open source license(s) involved.

## Pull Request Checklist

- Keep changes minimal and scoped to a single bug or packaging fix.
- Verify on at least one real machine or emulator and list the exact setup in the PR description.
- Report bugs and page-rendering problems via the structured YAML forms under **Issues**.
