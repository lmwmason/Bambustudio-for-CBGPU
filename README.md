# BambuStudio for CBGPU

> A customized fork of [BambuStudio](https://github.com/bambulab/BambuStudio) with CBGPU-specific modifications.

---

## 📌 About

This project is a fork of [bambulab/BambuStudio](https://github.com/bambulab/BambuStudio), modified for CBGPU use cases.  
It is designed to track upstream BambuStudio releases and merge updates while maintaining custom patches.

## 🚀 Features (CBGPU 3D Print Integration)

This fork adds direct integration with the **CBGPU 3D Printing Service Platform**:

- **Native CBGPU Tab**: A dedicated tab added to the top navigation bar of BambuStudio alongside Prepare, Preview, and Device.
- **CBGPU Auth & Account Sync**: Seamlessly log in using your CBGPU credentials.
- **One-Click Load to Plater ("딸깍" 로드)**: Automatically download requested 3MF / STL files from CBGPU Storage and load them directly into the BambuStudio 3D Plater with matching material and slicing presets.
- **Multi-Plate Tracking**: Track multi-plate print jobs plate by plate (`plates_completed`), transitioning to `done` upon completion.
- **Fail & Requeue Support**: If a print fails midway (adhesion loss, nozzle clog, filament exhaustion), click **"Fail & Requeue"** to atomically reset the job back to the `accepted` queue and free the printer back to `idle`.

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
