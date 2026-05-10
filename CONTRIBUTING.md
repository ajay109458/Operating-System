# Contributing to NovOS

Thank you for contributing to NovOS! This guide covers everything you need to make a great contribution.

## Quick Start

```bash
# 1. Fork and clone
git clone https://github.com/YOUR_USERNAME/novos
cd novos

# 2. Set up the development environment
./toolchain/build-cross-compiler.sh        # builds x86_64-elf cross-compiler
# OR use Docker:
make docker-run

# 3. Build and run
make run

# 4. Create your branch
git checkout -b fix/issue-123
# or
git checkout -b phase/5-buddy-allocator
```

## Development Environment

### Option A: Docker (recommended, no local deps)

```bash
make docker-build   # build the container once
make docker-run     # enter the container; run 'make run' inside
```

### Option B: Native (Linux/macOS)

Required tools:
- `x86_64-elf-gcc` cross-compiler (run `./toolchain/build-cross-compiler.sh`)
- `nasm` — assembler
- `qemu-system-x86_64` — emulator
- `gdb` — debugger
- `xorriso` + `grub-mkrescue` — for ISO builds

### Option C: VSCode Dev Container

Open the project in VSCode → "Reopen in Container" → everything pre-installed.

## Code Style

### C Code

- Standard: **C11** (`-std=c11`)
- Indentation: **4 spaces** (no tabs)
- Line length: **100 characters** max
- Function names: `subsystem_verb_noun` (e.g., `pmm_alloc_page`, `vmm_map`)
- Type names: `snake_case_t` suffix (e.g., `thread_t`, `pte_t`)
- Constants/macros: `UPPER_SNAKE_CASE`
- Headers: include guards using full path (`_NOVOS_MM_PMM_H_`)

```c
/* Good */
paddr_t pmm_alloc_page(void) {
    if (pmm_free == 0) {
        kernel_panic("pmm_alloc_page: out of memory");
    }
    /* ... */
}

/* Bad: no comment needed, no tabs, no trailing spaces */
paddr_t	allocPage(void){  // allocates a page
```

### Assembly

- Assembler: **NASM** (Intel syntax, not AT&T)
- Labels: `snake_case`, local labels with `.` prefix
- One instruction per line, aligned operands

### Comments

Only comment **why**, never **what**:

```c
/* Good: explains a non-obvious constraint */
/* PIC EOI must be sent AFTER reading ISR — early EOI causes spurious IRQ7 */
outb(PIC_MASTER_CMD, PIC_EOI);

/* Bad: just restates the code */
/* send end of interrupt */
outb(PIC_MASTER_CMD, PIC_EOI);
```

## Making Changes

### Types of contributions

| Type | Branch prefix | Label |
|------|--------------|-------|
| Bug fix | `fix/issue-NNN` | `bug` |
| New feature | `feature/name` | `enhancement` |
| Phase implementation | `phase/N-topic` | `phase/N` |
| Documentation | `docs/topic` | `documentation` |
| Tests | `test/topic` | `testing` |

### Commit messages

Follow the Conventional Commits format:

```
type(scope): short description

Longer explanation of WHY the change was made (not what — the diff shows that).
Reference: fixes #123
```

Types: `feat`, `fix`, `docs`, `test`, `refactor`, `chore`

Examples:
```
fix(pmm): prevent double-free by checking bitmap before freeing

The bitmap bit was being cleared without first checking if the page was
actually allocated. This allowed a page at 0x200000 to be freed twice,
corrupting the PMM state. Closes #47.

feat(sched): implement MLFQ starvation prevention via periodic boost

Every 500 ticks, all threads are moved to level 0. Without this,
CPU-bound threads that exhaust their slice are demoted to level 3
and never run again if the system is I/O-bound. Closes #89.
```

## Pull Request Process

1. **Self-review** — read your own diff before opening the PR.
2. **Test** — run `make test` and ensure it passes.
3. **Fill out the PR template** — especially the testing checklist.
4. **Request review** — tag a maintainer.
5. **Address review feedback** — add new commits (don't force-push during review).
6. **Squash if requested** — maintainers may ask for a clean history before merge.

## Architecture Decisions

Significant design changes require an **RFC** (Request for Comments):

1. Open a GitHub Discussion in the **RFC** category.
2. Use the RFC template (see `docs/architecture/rfc-template.md`).
3. Allow 7 days for community feedback.
4. Accepted RFCs become **ADRs** in `docs/architecture/decisions/`.

## Good First Issues

Look for the `good-first-issue` label. These are:
- Self-contained (no need to understand the whole codebase)
- Well-documented (clear expected behavior)
- Mentored (a maintainer will help you)

Great starting points:
- Add a missing format specifier to `printk` (e.g., `%ld`, `%zu`)
- Write a Phase N exercise solution in `tests/`
- Improve an error message in a panic handler
- Add a doc page for a phase you just completed

## Testing

```bash
make test           # run QEMU headless, check for NOVOS_TEST_PASS in serial output
make test DEBUG=1   # with extra verbose logging
```

Adding a new test: write a kernel function that:
1. Exercises the feature
2. Prints `[PASS] test_name` on success
3. Calls `kernel_panic()` on failure (CI catches panics)

## Community

- **Discord:** [discord.gg/novos](https://discord.gg/novos) — #help, #contributors, #showcase
- **Discussions:** GitHub Discussions — for RFCs, questions, ideas
- **Issues:** GitHub Issues — for bugs and feature requests

## Contributor Ladder

| Level | Requirements | Recognition |
|-------|-------------|-------------|
| Contributor | 1 merged PR | Listed in CONTRIBUTORS.md |
| Maintainer | 5+ PRs, active review | Triage permissions, listed in README |
| Core Team | Consistent contributions | Write access, decision making |

## Code of Conduct

Be kind. See [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).
