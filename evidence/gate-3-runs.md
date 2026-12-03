# Steady Chair gate, three runs in a row

Each run is a fresh clone of main at f52de06 and a clean build, on 2 Dec 2026, while other QNX test machines ran on the same PC (8 or 9 up).

```bash
bash scripts/build.sh && bash scripts/gate.sh
```

| Run | Commit | Rows passed |
| --- | --- | ---: |
| 1 | f52de06 | 8 of 8 |
| 2 | f52de06 | 8 of 8 |
| 3 | f52de06 | 8 of 8 |

Full table of run 3: [gate-20261202-160318.md](gate-20261202-160318.md).

## Run on main at 26cd863 (3 Dec 2026)

A fresh clone of main at 26cd863 (the fair speed cap compare in T5) and a clean build, while other QNX test machines ran on the same PC.

| Run | Commit | Rows passed | Time |
| --- | --- | ---: | ---: |
| 4 | 26cd863 | 8 of 8 | 297 s |

Full table: [gate-20261203-005224.md](gate-20261203-005224.md).
