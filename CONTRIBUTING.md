# Contributing to SAL Self-Host

Development happens on SACE `main`, and this repository is exported from it. A maintainer brings an accepted pull request into SACE, so your commits may appear on GitHub in a later export.

## Contributor License Agreement

You sign the [Contributor License Agreement](./CLA.md) once, before your first contribution is merged. You can open a pull request without signing.

- **You keep the copyright** in what you write.
- **Bryton Cooper gets a permanent license** to use it for anything, including commercial and closed-source products, and to license it under other terms.
- **Bryton Cooper owns the project.** Contributing does not give you a share in it or a right to payment.

**To sign,** wait for the CLA check to comment on your pull request. Read the agreement, then reply with this exact line:

```text
I have read the CLA version 1.0 and I hereby sign it.
```

Your signature covers all your past and future contributions to every SAL and SACE project. Each author and co-author of a pull request has to sign. AI tools cannot sign: the person who submits their output does.

Your GitHub account, comment and date are kept as the record, which is public in a public repository. If your employer may own your work, get its permission first. To sign for an organization, open an issue.

Contributions are also released to the public under the repository's [MIT License](./LICENSE).

## Before you open a pull request

Read [`AGENTS.md`](./AGENTS.md) for the project rules, and [Running the Tests](./README.md#running-the-tests) for the full list of checks. Start with the style gates:

```bash
python3 tests/oracle/check_style.py && python3 tests/oracle/check_naming.py
```
