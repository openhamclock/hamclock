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
| `build_wasm` | choice (`true`, `false`) | `true` | When `true`, builds and strips all four WebAssembly browser sizes and attaches `hamclock-wasm-<tag>.zip` to the GitHub release. Stable tags also get a Microsoft Store package, if its variables are set (section 3). A Wasm build failure stops the release. |
| `build_windows` | choice (`true`, `false`) | `true` | When `true`, builds and tests the Windows installer once the release is out, then attaches `HamClock-Setup.exe` to it. A Windows build failure doesn't stop the release. |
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

### Microsoft Store Variables

The Store package is built only when these repository **variables** (not secrets) are set. Copy the values
exactly from Partner Center, under the app's **Product identity** page:

| Variable | Partner Center value |
|---|---|
| `MSIX_IDENTITY` | Package/Identity/Name |
| `MSIX_PUBLISHER` | Package/Identity/Publisher (`CN=...`) |
| `MSIX_PUBLISHER_NAME` | Package/Properties/PublisherDisplayName |
| `MSIX_DISPLAY_NAME` | The app name reserved in the Store |

```bash
gh variable set MSIX_IDENTITY --body "<value>"
```

To make the package without a release, run the **Build Wasm** workflow by hand with a version; it saves the
same `HamClock-msix` artifact:

```bash
gh workflow run wasm.yml -f version=4.35.0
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

The release workflow runs `release`, then `docker`, `msix` and `windows` (ensuring Docker images are only built and pushed if the release succeeds).

### Job 1: `release`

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

### Job 2: `docker` *(Optional - enabled by default)*

*Can be skipped by passing `-f build_docker=false` via CLI or unchecking the box in the GitHub web UI.*

1. Sets up Docker Buildx and QEMU.
2. Logs in to Docker Hub using `DOCKERHUB_USERNAME` and `DOCKERHUB_TOKEN`.
3. Runs `./docker/build-image.sh -m` to build and push multi-platform images (`linux/amd64`, `linux/arm64`) tagged as `komacke/hamclock:$TAG` (and `latest` for stable releases).

### Job 3: `msix` *(Stable tags, once the Store variables are set)*

Packs the WebAssembly build, its launcher and Python into `HamClock-<version>.msix` on a Windows runner and keeps
it as the workflow artifact `HamClock-msix`. It isn't a release asset because it's unsigned until the Store signs it.

### Job 4: `windows` *(Optional - enabled by default)*

*Can be skipped by passing `-f build_windows=false` via CLI or unchecking the box in the GitHub web UI.*

1. Runs [`windows.yml`](.github/workflows/windows.yml), which builds `HamClock-Setup.exe` with MSYS2 on a Windows runner, then installs, runs, updates and uninstalls it as a test (see [`windows/README.md`](windows/README.md)).
2. `windows-attach` adds it to the release, and a link to it in the release notes.

If it fails, the release is out without the installer. Use **Re-run failed jobs** if it was a passing problem such as a download.

---

## 5. Institutional Knowledge & Release Checklist

*(Add pre-release and post-release procedures, notification lists, and operational steps here.)*

- [ ] Ensure `main` branch is clean and all CI tests (`tests.yml`, `compile-web.yml`, `compile-fb0.yml`) are passing.
- [ ] Update release notes / change logs if needed (`HC_RELEASE-stable.txt` / `HC_RELEASE-beta.txt`).
- [ ] Update documentation (`doc/HamClockUserGuide.pdf` or related files) if new features are introduced.
- [ ] Run `gh workflow run release.yml -f tag_name=<tag>`.
- [ ] Monitor build and verify assets on GitHub Release page (`gh release view <tag>`). `HamClock-Setup.exe` is added by its own job after the others.
- [ ] Verify multi-arch images on Docker Hub.
- [ ] **Google Play Console:** Once Google's review completes, open Google Play Console $\rightarrow$ **Publishing Overview** and click **Publish changes** to roll out the release to users (Open testing for beta, Production for stable).
- [ ] **Amazon Developer Console:**
  - **If Beta:** Open App $\rightarrow$ **Live App Testing** $\rightarrow$ **Start a new test** $\rightarrow$ **Copy from upcoming version** $\rightarrow$ select testers and start test.
  - **If Stable:** The upload is a draft by default: set DRM on the upcoming version, then submit it for review to become the Current Version. (With `amazon_submit_for_review=true` or `auto`, verify it shows as "Submitted for review".)
- [ ] **Vega OS (Fire TV):** Verify `org.openhamclock.hamclock-<tag>-vega-armv7.vpkg` is attached (a failed Vega build aborts the run). Submit it manually in the Amazon Developer Console (Vega app `org.openhamclock.hamclock`). The build number (git commit count) must be higher than the last submitted one.
- [ ] **Microsoft Store (stable only):** Download the `HamClock-msix` artifact from the workflow run and unzip it. In [Partner Center](https://partner.microsoft.com/dashboard), start an update of the app, upload the `.msix` and submit it. The Store signs it.
- [ ] **iOS / Apple Watch (separate workflow):** Released via [`.github/workflows/ios.yml`](.github/workflows/ios.yml) to TestFlight, not `release.yml` (currently uses `MARKETING_VERSION: 1.0.0` and the committed `ESPHamClock/version.cpp`).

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

