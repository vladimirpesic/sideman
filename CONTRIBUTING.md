# Contributing

Sideman is proprietary software by bass1st (see [LICENSE](LICENSE)). The
repository may be publicly visible during development, but it is not an open
source project.

- **No outside contributions.** Pull requests, patches and code suggestions
  from outside bass1st are not accepted and will be closed without review.
- **Bug reports and feedback** are welcome through GitHub issues while the
  repository is public. Do not include material you do not have the right to
  share, such as copyrighted audio or credentials.
- **Security issues:** report them privately to the repository owner through
  GitHub, not in a public issue.

## Internal workflow

Development follows [docs/DEVELOPMENT_PLAN.md](docs/DEVELOPMENT_PLAN.md)
(owner-controlled). Work is tracked in [docs/PROGRESS.md](docs/PROGRESS.md),
decisions in [docs/DECISIONS.md](docs/DECISIONS.md) and user-visible changes in
[CHANGELOG.md](CHANGELOG.md).

- Commits follow [Conventional Commits](https://www.conventionalcommits.org/)
  (`feat(engine): …`, `test(ui): …`) and stay small.
- One branch and pull request per phase (or per task for large tasks);
  squash-merged into `main` after CI passes.
- Production code only and real tests only (plan §0.2 and §10); CI gates are
  never weakened.
