# BambuStudio for CBGPU

> A customized fork of [BambuStudio](https://github.com/bambulab/BambuStudio) with CBGPU-specific modifications.

---

## 📌 About

This project is a fork of [bambulab/BambuStudio](https://github.com/bambulab/BambuStudio), modified for CBGPU use cases.  
It is designed to track upstream BambuStudio releases and merge updates while maintaining custom patches.

## 🌿 Branch Structure

| Branch | Purpose |
|---|---|
| `main` | Synced with upstream `bambulab/BambuStudio:master` + our custom changes applied |
| `develop` | Active development branch for CBGPU customizations |
| `upstream-sync` | Mirrors upstream `bambulab/BambuStudio:master` exactly (do not commit here) |
| `feature/*` | Individual feature branches, merged into `develop` |

## 🔄 Syncing with Upstream BambuStudio

When a new BambuStudio version is released:

```bash
# 1. Fetch latest upstream
git fetch upstream

# 2. Update upstream-sync branch
git checkout upstream-sync
git merge upstream/master

# 3. Merge into main
git checkout main
git merge upstream-sync

# 4. Resolve any conflicts, then merge into develop
git checkout develop
git merge main
```

## 🛠️ Development Workflow

```bash
# Create a new feature
git checkout develop
git checkout -b feature/your-feature-name

# ... make changes ...

git add .
git commit -m "feat: your feature description"

# Merge back into develop
git checkout develop
git merge feature/your-feature-name
```

## 📋 Remotes

| Remote | URL |
|---|---|
| `origin` | https://github.com/lmwmason/Bambustudio-for-CBGPU |
| `upstream` | https://github.com/bambulab/BambuStudio |

## 📄 License

This project is based on BambuStudio and inherits its **GNU General Public License v2.0 (GPL-2.0)** license.  
See [LICENSE](./LICENSE) for details.

As required by GPL-2.0, all source code modifications are made publicly available in this repository.

---

*Based on BambuStudio by [Bambu Lab](https://bambulab.com)*
