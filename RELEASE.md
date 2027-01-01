# HamClock Release Process

This document describes how to initiate, monitor, and troubleshoot HamClock releases, along with the expected GitHub secrets, tag naming conventions, and pipeline architecture.

---

## 1. Initiating a Release via Command Line

HamClock releases are managed by the GitHub Actions workflow [`.github/workflows/release.yml`](.github/workflows/release.yml). Instead of navigating to the GitHub web interface, you can trigger and monitor releases directly from your terminal using the GitHub CLI (`gh`).

### Prerequisites

Ensure you have the GitHub CLI installed and authenticated:

```bash
# Check if logged in and verify token scopes (needs repo access)
gh auth status

# If needed, log in:
gh auth login
```

### Triggering the Release Workflow

#### Non-Interactive Command

Trigger the workflow by specifying the workflow file and the desired `tag_name`:

```bash
# Beta release example (Google Play Open Testing; Amazon upload left as a draft):
gh workflow run release.yml -f tag_name=v4.32b00.0

# Stable release example (Google Play Production; Amazon upload left as a draft):
gh workflow run release.yml -f tag_name=v4.32.0

# Optional: manually override Google Play track:
gh workflow run release.yml -f tag_name=v4.32.0 -f play_store_track=beta

# Optional: stage Google Play upload as draft (required if review was rejected or blocked from auto-submit):
gh workflow run release.yml -f tag_name=v4.32.0 -f play_store_changes_not_sent_for_review=true

# Optional: manually override Amazon submission behavior (default false = draft):
gh workflow run release.yml -f tag_name=v4.32.0 -f amazon_submit_for_review=true
gh workflow run release.yml -f tag_name=v4.32.0 -f amazon_submit_for_review=auto

# Optional: create as a draft release:
gh workflow run release.yml -f tag_name=v4.32.0 -f publish_release=false

# Optional: skip GitHub Docker build (e.g. if building Docker image locally):
gh workflow run release.yml -f tag_name=v4.32.0 -f build_docker=false

# Optional: skip uploading to Google Play Store:
gh workflow run release.yml -f tag_name=v4.32.0 -f push_play_store=false

# Optional: skip uploading to Amazon Appstore:
gh workflow run release.yml -f tag_name=v4.32.0 -f push_amazon_appstore=false

# Optional: skip the Vega OS (Fire TV) package:
gh workflow run release.yml -f tag_name=v4.32.0 -f build_vega=false

# Optional: also build the Vega aarch64 package (armv7 only by default):
gh workflow run release.yml -f tag_name=v4.32.0 -f build_vega_aarch64=true

# Optional: skip the WebAssembly (browser) bundle:
gh workflow run release.yml -f tag_name=v4.32.0 -f build_wasm=false

# Optional: skip the Windows installer:
gh workflow run release.yml -f tag_name=v4.32.0 -f build_windows=false

# Optional: skip the Linux packages (.deb and .rpm):
gh workflow run release.yml -f tag_name=v4.32.0 -f build_linux=false

# Optional: skip the iOS / Apple Watch TestFlight build:
gh workflow run release.yml -f tag_name=v4.32.0 -f build_ios=false

# Optional: target a specific branch (defaults to main)
gh workflow run release.yml --ref main -f tag_name=v4.32.0
```

#### Interactive Command

To run interactively, run `gh workflow run` with no arguments. `gh` will prompt you to select the workflow, enter the `tag_name`, and configure the release options:

```bash
gh workflow run
```

*(Note: Specifying `release.yml` directly as an argument, e.g. `gh workflow run release.yml`, tells `gh` to run non-interactively, so it dispatches immediately using default values rather than prompting).*

#### Workflow Inputs (`workflow_dispatch`)

| Input | Type | Default | Description |
|---|---|---|---|
| `tag_name` | string | `v0.0.0` | Version tag to release (e.g., `v4.32.0` or `v4.32b00.0`). |
| `publish_release` | choice (`true`, `false`) | `true` | When `true`, publishes the release immediately. Set to `false` to create as a draft. |
| `build_docker` | choice (`true`, `false`) | `true` | When `true`, builds and pushes the multi-platform Docker image. |
| `push_play_store` | choice (`true`, `false`) | `true` | When `true`, uploads the Android AAB to Google Play. |
| `play_store_track` | choice (`auto`, `beta`, `production`, `internal`) | `auto` | Target Google Play track. `auto` sends beta tags (`*b*`) to Open testing (`beta`) and stable tags to Production (`production`). |
| `play_store_changes_not_sent_for_review` | choice (`false`, `true`) | `false` | When `true`, stages the upload as a draft in Google Play without auto-submitting for review. Required when Google Play locks automated API submissions following a review rejection or pending policy declaration. |
| `push_amazon_appstore` | choice (`true`, `false`) | `true` | When `true`, uploads the Android APK and Vega OS package (`.vpkg`) to the Amazon Appstore. |
| `build_vega` | choice (`true`, `false`) | `true` | When `true`, builds the Vega OS (Fire TV) package (`.vpkg`) and attaches it to the GitHub release. A Vega build failure stops the release. |
| `build_vega_aarch64` | choice (`false`, `true`) | `false` | When `true`, also builds the Vega aarch64 package. No arm64 Vega device is known, so only armv7 is built by default. Both arches can share one build number, so aarch64 can be added later. |
| `build_wasm` | choice (`true`, `false`) | `true` | When `true`, builds and strips all four WebAssembly browser sizes and attaches `hamclock-wasm-<tag>.zip` to the GitHub release. A Wasm build failure stops the release. |
| `build_windows` | choice (`true`, `false`) | `true` | When `true`, builds the Windows installer (`HamClock-Setup.msi`) in parallel with `build` and attaches it to the GitHub release (installer tests run on PRs/`main` pushes, skipped on releases). A Windows build failure stops the release before the tag is created. |
| `build_linux` | choice (`true`, `false`) | `true` | When `true`, builds the `.deb` and `.rpm` packages for amd64 and arm64 in parallel with `build`, attaches them to the GitHub release and updates the apt and dnf repositories (not for a draft). A build failure stops the release before the tag is created. |
| `build_ios` | choice (`true`, `false`) | `true` | When `true` and `IOS_BUNDLE_ID` is set, archives iOS / Apple Watch in parallel with `build` and uploads to TestFlight last after `release`. An iOS build failure stops the release before the tag is created; an upload failure only logs a warning. |
| `amazon_submit_for_review` | choice (`false`, `true`, `auto`) | `false` | When `false`, the upload is left as a draft upcoming version (`--skip-commit`), so DRM can be set in the console before submitting by hand. `true` submits directly for review. `auto` submits stable tags directly for review and leaves beta tags as a draft for Live App Testing (LAT). |

### Monitoring the Workflow

#### Live Progress Watch

To stream progress for the newly triggered run:

```bash
# Watch the latest workflow run interactively
gh run watch
```

#### Listing Workflow Runs

To view recent release runs and their statuses:

```bash
gh run list --workflow=release.yml -L 5
```

#### Viewing Logs and Failures

To inspect the logs of a specific run:

```bash
# View summary of a run
gh run view <RUN_ID>

# View full logs or failed steps
gh run view <RUN_ID> --log
gh run view <RUN_ID> --log-failed

# Cancel a running workflow:
gh run cancel <RUN_ID>

# Force cancel if a run is unresponsive (e.g., during long-running Docker builds):
gh run cancel <RUN_ID> --force
```

#### Verifying the Created Release

Once the pipeline completes:

```bash
# View release details and uploaded assets
gh release view <TAG_NAME>

# Example:
gh release view v4.32b00.0
```

---

## 2. Tag Naming Convention

The release workflow parses and validates the `tag_name` input with the following regex:

```bash
HC_VER_PATTERN='^[0-9]+\.[0-9]+(b[0-9][0-9])?$'
```

The workflow strips the leading `v` / `V` and strips the trailing patch component (`.*`):
- `TAG`: The full Git tag name (e.g., `v4.32.0` or `v4.32b00.0`).
- `HC_TAG`: The version embedded into HamClock sources (`ESPHamClock/version.cpp`) and asset file names.

### Allowed Formats

| Release Type | Tag Pattern | Example Tag | Derived `HC_TAG` |
|---|---|---|---|
| **Stable** | `v<major>.<minor>.<patch>` | `v4.32.0` | `4.32` |
| **Beta** | `v<major>.<minor>b<beta_num>.<patch>` | `v4.32b00.0` | `4.32b00` |

> [!IMPORTANT]
> Always include the trailing `.0` (or patch number) in `tag_name`. If omitted (e.g. `v4.32`), the pipeline's regex validation will fail and immediately abort the run.
>
> The pipeline also performs an automated pre-flight check at step 1 to verify that the tag or GitHub release does not already exist. If an existing release is detected, the run aborts immediately to avoid building or deploying duplicate releases.

### Platform Version Mapping

Stores enforce different version formats and ordering rules. How each build derives its version from the Git tag (examples for `v4.35b07.0`, `v4.35.0`, and `v4.35.1`):

| Platform | Field(s) | `v4.35b07.0` | `v4.35.0` | `v4.35.1` | Build / Uniqueness | Source |
|---|---|---|---|---|---|---|
| **Engine (`version.cpp`)** | `hc_version` | `4.35b07` | `4.35` | `4.35` | — | `release.yml` |
| **Android** | `versionName` / `versionCode` | `4.35b07.0` | `4.35.0` | `4.35.1` | `git rev-list --count HEAD` (`edge` off-tag) | `android/app/build.gradle.kts` |
| **Vega OS (Fire TV)** | `--build-version` / `--build-number` | `4.35b07.0` | `4.35.0` | `4.35.1` | `git rev-list --count HEAD` (`edge` off-tag) | `vega/scripts/version.js` |
| **iOS / Apple Watch** | `MARKETING_VERSION` / `CURRENT_PROJECT_VERSION` | `4.35.0` | `4.35.0` | `4.35.1` | `git rev-list --count HEAD` | `.github/workflows/ios.yml` |
| **Windows (`.exe` & MSIX)** | `VERSION_NUMBERS` / `Identity/@Version` | `4.35.7.0` | `4.35.100.0` | `4.35.101.0` | Beta `<100`, release `100 + patch`, 4th always `0` | `windows/build.sh` |
| **Linux (`.deb` & `.rpm`)** | `Version` | `4.35~b07.0` | `4.35.0` | `4.35.1` | `~` sorts betas before the release | `linux/build.sh` |
| **Pebble** | `package.json` `version` | `0.0.<commits>` | `4.35.0` | `4.35.1` | Betas/CI are sideload-only | `.github/workflows/pebble.yml` |

> [!NOTE]
> **Why Microsoft Store folds the patch number into the 3rd slot:** Partner Center requires every submitted version to be strictly higher than the published version and reserves the 4th (`Revision`) slot for the Store itself (`x.y.z.0`). That leaves 3 integers to carry both version and beta-before-release ordering. Beta patch digits (e.g. `b07.1`) are dropped in the MSIX version; `bXX.1` betas are not expected to be submitted to the Store.
>
> **Apple** avoids this because `MARKETING_VERSION` (user-facing) and `CURRENT_PROJECT_VERSION` (uniqueness/ordering) are separate fields, so multiple TestFlight betas can share `4.35.0` while TestFlight distinguishes them by build number.

---

## 3. Required GitHub Secrets

The release workflow requires secrets for Android code signing and Docker Hub publishing.

### Current Secrets Reference

| Secret Name | Required By | Description |
|---|---|---|
| `ANDROID_KEYSTORE_BASE64` | Android Build | Base64-encoded release `.keystore` / `.jks` file used by Gradle to sign release APK and AAB. |
| `ANDROID_KEYSTORE_PASSWORD` | Android Build | Password unlocking the release keystore file. |
| `ANDROID_KEY_ALIAS` | Android Build | Key alias inside the keystore for the HamClock release key. |
| `ANDROID_KEY_PASSWORD` | Android Build | *(Optional)* Key password. If unset or blank, Gradle falls back to `ANDROID_KEYSTORE_PASSWORD`. |
| `DOCKERHUB_USERNAME` | Docker Job | Docker Hub account username (e.g., `komacke`). |
| `DOCKERHUB_TOKEN` | Docker Job | Docker Hub Personal Access Token (PAT) with write/push permissions. |
| `AMAZON_APPSTORE_CLIENT_ID` | Amazon Upload | Client ID from the Amazon Appstore API Access Security Profile. |
| `AMAZON_APPSTORE_CLIENT_SECRET` | Amazon Upload | Client Secret from the Amazon Appstore API Access Security Profile. |
| `AMAZON_APPSTORE_APP_ID` | Amazon Upload | App ID of the application in the Amazon Developer Console. |
| `LINUX_REPO_GPG_KEY` | Linux repositories (`linux-repo.yml`) | Private key that signs the apt and dnf repositories. See [Linux package repositories](#linux-package-repositories). |
| `ASC_KEY_ID` | iOS (`ios.yml`) | App Store Connect API Key ID. |
| `ASC_ISSUER_ID` | iOS (`ios.yml`) | App Store Connect API Issuer ID. |
| `ASC_KEY_P8` | iOS (`ios.yml`) | Full text of the App Store Connect `.p8` private key. |

### iOS / Apple Watch Variables

The `ios` job runs only when `IOS_BUNDLE_ID` is set as a repository **variable** (not a secret). See [`ios/README.md`](ios/README.md) for setup details:

| Variable | Value |
|---|---|
| `IOS_BUNDLE_ID` | App bundle ID (e.g., `org.openhamclock.hamclock`) |
| `APPLE_TEAM_ID` | 10-character Apple Developer Team ID |

### Microsoft Store Variables

The Windows Store package (`HamClock-Windows-msix`, attached to releases as `HamClock-Windows-<tag>.msix`) and the browser/wasm Store package (`wasm.yml`) are built with Store identity only when these repository **variables** (not secrets) are set. Copy the values exactly from Partner Center, under the app's **Product identity** page:

| Variable | Partner Center value |
|---|---|
| `MSIX_IDENTITY` | Package/Identity/Name |
| `MSIX_PUBLISHER` | Package/Identity/Publisher (`CN=...`) |
| `MSIX_PUBLISHER_NAME` | Package/Properties/PublisherDisplayName |
| `MSIX_DISPLAY_NAME` | The app name reserved in the Store |

```bash
gh variable set MSIX_IDENTITY --body "<value>"
```

Without `MSIX_IDENTITY`, `windows.yml` still builds and tests a local test MSIX but does not upload the `HamClock-Windows-msix` artifact. To build the legacy browser-based package without a release, run the **Build Wasm** workflow by hand with a version (`HamClock-msix`):

```bash
gh workflow run wasm.yml -f version=4.35.0
```

### Linux package repositories

[`linux-repo.yml`](.github/workflows/linux-repo.yml) puts apt and dnf repositories on GitHub Pages, made from the packages attached to the GitHub releases: `stable/` has the newest stable release, `beta/` the newest release of either kind. The repositories and the `.rpm` files in them are signed; apt and dnf refuse them otherwise. (The `.rpm` attached to the GitHub release is not signed.)

Setup, once, by an admin or maintainer of the repository:

1. **Settings -> Pages -> Source: GitHub Actions**. It replaces anything else published on the repository's Pages.
2. Make a key and store it. Keep a backup of `linux-repo.key` offline: with a new key, everyone has to set up the repository again.

```bash
gpg --batch --passphrase '' --quick-generate-key 'HamClock packages' rsa4096 sign never
gpg --armor --export-secret-keys 'HamClock packages' > linux-repo.key
gh secret set LINUX_REPO_GPG_KEY -R openhamclock/hamclock < linux-repo.key
```

Until the key is set, releases only log a warning and still get their `.deb` and `.rpm` files. After publishing a draft, or deleting a bad release, update the repositories by hand:

```bash
gh workflow run linux-repo.yml
```

### Inspecting and Managing Secrets via CLI

```bash
# List repository secrets
gh secret list

# Set or update a secret
gh secret set DOCKERHUB_TOKEN

# Encode and upload an Android keystore:
base64 -w 0 path/to/release.keystore | gh secret set ANDROID_KEYSTORE_BASE64
```

---

## 4. Pipeline Jobs & Artifacts

The release workflow runs `build`, `windows`, `linux`, and `ios` (archive only) in parallel. Only if all enabled builds succeed does `release` create the git tag and GitHub release page, then upload to Google Play and Amazon Appstore; `ios-upload` (TestFlight) runs last and logs a warning instead of aborting on failure. `docker` and `linux-repo` run after `release`.

### Job 1: `build` (`ubuntu-latest`)

1. **Version Injection:**
   - Patches `ESPHamClock/version.cpp` with `HC_TAG`.
   - Creates `VERSION.txt` containing `TAG=$TAG`.
   - Patches `docker/manage-hc-docker.sh` with `HC_MANAGER_VERSION=$TAG`.
2. **Archives Packaging:**
   - `dist/ESPHamClock-V$HC_TAG.zip` (standalone HamClock source zip).
   - `dist/hamclock-contrib-V$HC_TAG.zip` (contrib zip).
3. **Android Build & App Store Uploads:**
   - Runs `./gradlew assembleRelease bundleRelease` with JDK 17.
   - Outputs release `.apk` (direct install) and `.aab` (Google Play Store bundle).
   - **Google Play Store (`push_play_store`):**
     - Automatically selects target track based on the release tag:
       - **Beta tags** (`*b*`, e.g. `v4.32b00.0`) $\rightarrow$ **Open testing** (`beta` track).
       - **Stable tags** (e.g. `v4.32.0`) $\rightarrow$ **Production** (`production` track).
       - Can be overridden via `play_store_track` (`auto`, `beta`, `production`, `internal`).
     - Submits with `status: completed` to immediately trigger Google's automated/manual review queue.
     - **Handling Review Rejections or Blocked Auto-Submissions (`changesNotSentForReview`):** If a previous release was rejected or Google Play requires manual confirmation for policy changes, Google's API rejects automated submissions with `Changes cannot be sent for review automatically. Please set the query parameter changesNotSentForReview to true.` In this situation, set `play_store_changes_not_sent_for_review=true`. The workflow will successfully stage the `.aab` in Google Play Console without error, allowing you to review the changes and click **Send changes for review** manually from the console UI.
     - **Managed Publishing:** Because Managed Publishing is turned ON in Google Play Console, approved releases do *not* go live automatically. Instead, they wait in Google Play Console under **Publishing Overview** -> **Ready to publish**, giving you the final manual control to send changes live to users.
   - **Amazon Appstore (`push_amazon_appstore`):**
     - By default (`amazon_submit_for_review=false`), uploads the APK, Vega `.vpkg` (if built), and release notes to an "Upcoming Version" draft with `--skip-commit`, for every tag. Set DRM in the Amazon Developer Console, then submit by hand.
     - With `amazon_submit_for_review=auto`, the mode follows the release tag:
       - **Beta tags** (`*b*`): Uploads APK and release notes to an "Upcoming Version" draft with `--skip-commit`. Because Amazon lacks a public REST API for Live App Testing (LAT), this prepares everything as a draft. In the Amazon Developer Console, go to **Live App Testing** $\rightarrow$ **Start a new test** $\rightarrow$ **Copy from upcoming version** and click **Start test**.
       - **Stable tags**: Commits the edit session to submit directly for Amazon review to become the live "Current Version".
     - `amazon_submit_for_review=true` always submits directly for review.
4. **Vega OS (Fire TV) Build (`build_vega`):**
   - Installs the pinned Vega SDK (`VEGA_SDK_VERSION`, currently `2.0.13986`) non-interactively, with SDK telemetry opted out.
   - Runs `vega/scripts/build.sh Release` for armv7, plus aarch64 when `build_vega_aarch64=true`.
   - Version = `TAG` without the leading `v` (e.g. `4.32.0`); build number = git commit count, as for Android's `versionCode` (`vega/scripts/version.js`).
   - Outputs `dist/org.openhamclock.hamclock-$TAG-vega-<arch>.vpkg`.
   - A Vega build failure aborts the release.
   - Appstore upload: when `push_amazon_appstore` is `true`, the `.vpkg` is automatically uploaded alongside the APK to the Amazon Appstore (a failed `.vpkg` upload only emits a warning).
5. **GitHub Release Publication:**
   - Creates the GitHub Release via `gh release create`. By default creates an active, published release; can be created as a draft using `-f publish_release=false`.
   - Builds `dist/release-notes.md` with grouped download links, a link to release notes, and the output of the `releases/generate-notes` API.
   - Attaches:
     - `docker/manage-hc-docker-$TAG.sh`
     - `debian/install-hc-rpi`
     - `dist/ESPHamClock-V$HC_TAG.zip`
     - `old-versions/ESPHamClock-V3.10.zip`
     - `old-versions/ohb.hamclock.app_ESPHamClock-V3.10.ino.bin`
     - `dist/hamclock-contrib-V$HC_TAG.zip`
     - `doc/HamClockUserGuide.pdf`
     - `doc/compatibility.json`
     - `dist/org.openhamclock*.apk`
     - `dist/org.openhamclock*.aab`
     - `dist/org.openhamclock.hamclock-$TAG-vega-armv7.vpkg` (and `-vega-aarch64.vpkg` if built)
     - `dist/hamclock-wasm-$TAG.zip` (unless `build_wasm=false`)
     - `dist/HamClock-Setup.msi` (unless `build_windows=false`)
     - `dist/hamclock-$TAG-{amd64,arm64}.{deb,rpm}` (unless `build_linux=false`)
     - `dist/HamClock-iOS-$TAG.xcarchive.zip` (when `ios` ran; unsigned archive for TestFlight re-upload, not directly installable)

   *(Creating the tag/GitHub release and uploading to Google Play / Amazon run in the **`release`** job after `build`, `windows`, and `ios` all succeed or are skipped; TestFlight upload runs last in **`ios-upload`**.)*

### Job 2: `windows` *(Optional - enabled by default)*

*Can be skipped by passing `-f build_windows=false` via CLI or unchecking the box in the GitHub web UI.*

Runs [`windows.yml`](.github/workflows/windows.yml) in parallel with `build`, building `HamClock-Setup.msi` with MSYS2 and WiX on a Windows runner and packing the unsigned Microsoft Store package (`HamClock-Windows-msix`, uploaded when `MSIX_IDENTITY` is set). See [Platform Version Mapping](#platform-version-mapping) and [`windows/README.md`](windows/README.md); installer and MSIX tests run on PRs/`main` pushes and are skipped on releases. A failure aborts the workflow before the tag is created.

### Job 3: `ios` *(Optional - enabled by default when `IOS_BUNDLE_ID` is set)*

*Can be skipped by passing `-f build_ios=false` via CLI or unchecking the box in the GitHub web UI.*

Runs [`ios.yml`](.github/workflows/ios.yml) (`phase: archive`) in parallel with `build` on a macOS runner, deriving a 3-part numeric `MARKETING_VERSION` from the release tag and using git commit count for `CURRENT_PROJECT_VERSION` (matching Android and Vega), then archives and saves the `.xcarchive` artifact (locally signing the Watch app entitlements). A failure aborts the workflow before the tag is created.

### Job 4: `release` (`ubuntu-latest`, `needs: [build, windows, ios]`)

Downloads `release-assets` (and `HamClock-Setup` / `HamClock-Windows-msix` if built, renaming the MSIX to `HamClock-Windows-$TAG.msix`), runs `gh release create` (creating the git tag and GitHub release page), then runs the Google Play and Amazon Appstore uploads.

### Job 5: `ios-upload` (`needs: [release, ios]`)

Runs [`ios.yml`](.github/workflows/ios.yml) (`phase: upload`, `allow_upload_failure: true`) on a macOS runner after `release` completes. Downloads the archived `.xcarchive` from the `ios` job, verifies the Watch app group entitlement, and uploads to TestFlight. A failure logs a warning and does not abort the release workflow.

### Job 6: `docker` *(Optional - enabled by default)*

*Can be skipped by passing `-f build_docker=false` via CLI or unchecking the box in the GitHub web UI.*

1. Sets up Docker Buildx and QEMU.
2. Logs in to Docker Hub using `DOCKERHUB_USERNAME` and `DOCKERHUB_TOKEN`.
3. Runs `./docker/build-image.sh -m` to build and push multi-platform images (`linux/amd64`, `linux/arm64`) tagged as `komacke/hamclock:$TAG` (and `latest` for stable releases).
4. A login, build, or push failure logs a warning and does not abort the release workflow.

### Job 7: `linux` and `linux-repo` *(Optional - enabled by default)*

*Can be skipped by passing `-f build_linux=false` via CLI or unchecking the box in the GitHub web UI.*

`linux` runs [`linux.yml`](.github/workflows/linux.yml) in parallel with `build`, making the `.deb` and `.rpm` packages on amd64 and arm64 runners; its tests run on PRs/`main` pushes and are skipped on releases. A failure aborts the workflow before the tag is created. After `release`, `linux-repo` updates the [apt and dnf repositories](#linux-package-repositories) with `allow_failure: true` (a failure logs a warning and does not abort the release workflow). See [`linux/README.md`](linux/README.md).

---

## 5. Institutional Knowledge & Release Checklist

*(Add pre-release and post-release procedures, notification lists, and operational steps here.)*

- [ ] Ensure `main` branch is clean and all CI tests (`tests.yml`, `compile-web.yml`, `compile-fb0.yml`) are passing.
- [ ] Update release notes / change logs if needed (`HC_RELEASE-stable.txt` / `HC_RELEASE-beta.txt`).
- [ ] Update documentation (`doc/HamClockUserGuide.pdf` or related files) if new features are introduced.
- [ ] Run `gh workflow run release.yml -f tag_name=<tag>`.
- [ ] Monitor build and verify assets on GitHub Release page (`gh release view <tag>`).
- [ ] Verify multi-arch images on Docker Hub.
- [ ] **Google Play Console:** Once Google's review completes, open Google Play Console $\rightarrow$ **Publishing Overview** and click **Publish changes** to roll out the release to users (Open testing for beta, Production for stable).
- [ ] **Amazon Developer Console:**
  - **If Beta:** Open App $\rightarrow$ **Live App Testing** $\rightarrow$ **Start a new test** $\rightarrow$ **Copy from upcoming version** $\rightarrow$ select testers and start test.
  - **If Stable:** The upload is a draft by default: set DRM on the upcoming version, then submit it for review to become the Current Version. (With `amazon_submit_for_review=true` or `auto`, verify it shows as "Submitted for review".)
- [ ] **Vega OS (Fire TV):** Verify `org.openhamclock.hamclock-<tag>-vega-armv7.vpkg` is attached (a failed Vega build aborts the run). Submit it manually in the Amazon Developer Console (Vega app `org.openhamclock.hamclock`). The build number (git commit count) must be higher than the last submitted one.
- [ ] **Microsoft Store:** Download `HamClock-Windows-<tag>.msix` from the GitHub Release (built by `windows.yml` when `MSIX_IDENTITY` is set) and submit it in [Partner Center](https://partner.microsoft.com/dashboard).
- [ ] **iOS / Apple Watch:** Called by `release.yml` via [`.github/workflows/ios.yml`](.github/workflows/ios.yml) to upload to TestFlight once `IOS_BUNDLE_ID` is set (derives 3-part numeric `MARKETING_VERSION` from the release tag and uses git commit count for `CURRENT_PROJECT_VERSION`, matching Android/Vega).

---

## 6. Verified Commits & Tags (SSH Signing Keys)

If your local git environment is configured to sign commits or tags with SSH (`commit.gpgsign=true` / `tag.gpgsign=true`), GitHub requires that your public key be registered specifically as a **Signing Key** (rather than only an Authentication Key):

1. Check your public key:
   ```bash
   cat ~/.ssh/git-signing.pub
   ```
2. Go to **GitHub Settings -> [SSH and GPG keys](https://github.com/settings/keys)**.
3. Click **New SSH Key**.
4. In the **Key type** dropdown, select **Signing Key**.
5. Paste your public key and save.

*(Alternatively, run `gh auth refresh -h github.com -s admin:ssh_signing_key` and then `gh ssh-key add ~/.ssh/git-signing.pub --type signing`)*.

Once added as a signing key, GitHub will mark your releases, tags, and commits with the green **Verified** badge.

