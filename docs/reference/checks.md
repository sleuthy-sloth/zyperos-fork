# The checks

Every check of ZyperOS, and what it holds. Run one with `make` and its name. This table is made from the checks' own files each time the website is built, so the newest checks can be a few merges away.

## How to use it

Type a word in the field to find the checks that read what you changed: a file's name, a screen, a handheld.

```sh title="Terminal"
make check-strings          # one check
make preflight              # the quick checks, and every check your change touches
```

Before a pull request, run `make preflight`. [Contributing to ZyperOS](../../CONTRIBUTING.md) says what else a pull request needs.

## All of them

<!-- checks-table -->
