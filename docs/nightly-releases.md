# Signed nightly releases

The Release packages action builds all products from the same commit. A
scheduled run starts daily at 08:23 UTC. To start one manually, select
**Release packages**, choose **main**, enable **Build signed prerelease
packages from main**, and leave the existing release tag blank.

Each public nightly includes a Developer ID-signed and notarized Apple Silicon
Mac ZIP, Android APK and AAB signed with the Cara upload key, and unsigned
Linux and Windows packages. The Mac app supports JIT and FastInterp.
The unsigned iOS GLES3 IPA stays in Actions artifacts. TestFlight signing
runs separately and is never required to publish a nightly.

The nightly uploads a GitHub prerelease only after both signed products
pass verification. It includes signing and source receipts plus
`SHA256SUMS.txt`. The nightly never replaces the latest stable release.
Builds without both sets of signing credentials retain their unsigned
workflow artifacts and identify missing secret names in the run summary.

## Release candidates

Use `Cara.RC.YYYYMMDDNN` for the GitHub prerelease title and tag. Use the UTC
release date and a two-digit sequence starting at `01` for that day. For
example, the first candidate on November 23, 2026 is `Cara.RC.2026112301`.

Dispatch **Release packages** on **main** with the **RC version** input
set to this tag. Leave both the nightly switch and the existing release
tag blank. Each run pins one source commit for all five platforms and
publishes a numbered prerelease after verification. The candidate contains:

- A Developer ID-signed and notarized Apple Silicon Mac ZIP.
- An unsigned arm64 GLES3 IPA for personal sideloading. Re-sign it before
  installing. TestFlight remains a separate Apple distribution channel.
- An ARM64 Android APK and a Play Console AAB signed with the configured
  upload key. Users with a Play installation should update through the Play
  testing track because Play may sign installs with a different key.
- A Linux x86-64 SDL/OpenGL archive for Ubuntu 24.04 with FastInterp.
- An unsigned Windows x86-64 SDL/OpenGL ZIP with FastInterp.
- Build receipts and `SHA256SUMS.txt`.

Choose **Build all candidate packages as Actions artifacts** to verify the
five builds from a branch without release signing or publication. Get the
platform packages from that run’s **Artifacts** section.

An existing tag or release blocks reuse of the version. If the Mac or Android
signing configuration is unavailable, the build artifacts remain in Actions
and no numbered release is published. Stable releases and scheduled nightlies
retain their existing tags and package policies.

The landing page links to the newest published numbered candidate with its
complete platform set and checksums. The first numbered candidate and the
older experimental Android download remain fallbacks when the public release
listing is unavailable.

## Signing environment

Before adding secrets, create a GitHub Actions environment named
`nightly-signing` under **Settings → Environments**. Select the
deployment rules that allow only the `main` branch. The package build
jobs need no secrets. Only the signing job uses this environment.

Add the following as **environment secrets**. Avoid repository-level
signing secrets, which could be used by another branch's workflow.

| Secret | Value |
| --- | --- |
| `CARA_MAC_CERTIFICATE_BASE64` | Base64-encoded Developer ID Application PKCS#12 export issued for automated releases |
| `CARA_MAC_CERTIFICATE_PASSWORD` | Password for that PKCS#12 export |
| `CARA_NOTARY_KEY_BASE64` | Base64-encoded App Store Connect team API private key used by the notary service |
| `CARA_NOTARY_KEY_ID` | App Store Connect API key ID |
| `CARA_NOTARY_ISSUER_ID` | App Store Connect API issuer ID |
| `CARA_IOS_CERTIFICATE_BASE64` | Base64-encoded Apple Distribution PKCS#12 export for the iOS build |
| `CARA_IOS_CERTIFICATE_PASSWORD` | Password for that PKCS#12 export |
| `CARA_IOS_APP_STORE_PROFILE_BASE64` | Base64-encoded iOS App Store distribution provisioning profile for `com.dmikey.cara` that includes the distribution certificate |
| `CARA_ANDROID_KEYSTORE_BASE64` | Base64-encoded Android upload keystore for `org.cara.emu` |
| `CARA_ANDROID_KEYSTORE_PASSWORD` | Android upload keystore password |
| `CARA_ANDROID_KEY_ALIAS` | Android upload key alias |
| `CARA_ANDROID_KEY_PASSWORD` | Android upload key password |

Set the `nightly-signing` environment variable
`CARA_ANDROID_UPLOAD_CERT_SHA256` to the expected upload certificate
fingerprint from Play Console. Build version codes use the release workflow run
number plus the optional repository variable `CARA_ANDROID_VERSION_CODE_BASE`.
Set the offset so new codes exceed the highest version already uploaded to
Play Console.


Use dedicated automation signing material and keep it in Actions secrets.
Private keys and PKCS#12 files stay in temporary runner storage. A public
IPA contains the App Store provisioning profile used for its signature.
The workflow rejects development, ad hoc and enterprise profiles to
avoid exposing registered device identifiers or using enterprise signing
for a public download. The workflow does not submit the IPA to App Store
Connect or publish it to TestFlight.

The current GitHub build uses the source in `main`. Local device-test
builds and their private shader catalogs are outside this workflow.

## Consolidated signing and private TestFlight

The scheduled nightly now builds Android, Linux and Windows alongside Apple from one source commit. It publishes only after the matching signing/build receipts and digests pass. Linux and Windows remain unsigned SDL/OpenGL packages.

For a new private TestFlight delivery, dispatch **Release packages** on main with **testflight** enabled and all other publishing inputs disabled. This builds the current iOS source, signs with the configured Cara App Store profile, verifies source identity and the no-JIT policy, then uploads to Apple. The signed IPA is not attached to Actions or GitHub Releases and is removed from the transient runner. The original one-off build1 upload workflow is historical, not the current upload route.

For notarization the Mac job prefers the dedicated CARA_NOTARY credentials.
When those are absent it uses the existing CARA_ASC_UPLOAD_KEY_BASE64,
CARA_ASC_UPLOAD_KEY_ID and CARA_ASC_UPLOAD_ISSUER_ID environment secrets.
Use one complete set. The iOS certificate and provisioning profile are
required only for the private TestFlight job.

## Release notes

Add user-facing changes to [CHANGELOG.md](../CHANGELOG.md) under **Latest changes**.
Nightlies and release candidates use that section from the commit being built.
The workflow keeps download and signing instructions below the changes.

For a stable release, move the relevant bullets under a heading such as
`## 0.1.2` before tagging the commit. Both `0.1.2` and `v0.1.2` select that
section. Keep at least one bullet under **Latest changes** before the next
nightly. A missing, empty or duplicate entry stops the packaging workflow.

The stable workflow updates the notes on an existing GitHub release. It
preserves text outside the generated comment markers. It does not create
a stable release or update the App Store listing. Preview the notes locally
with `python3 tools/release_notes.py --output notes.md`. Add `--tag v0.1.1`
to preview a stable version.
