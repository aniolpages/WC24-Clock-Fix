# WC24 Clock Fix

WC24 Clock Fix is a small Wii Homebrew utility that repairs the internal WC24/KD time state used by the News and Forecast Channels. This state is separate from the date and time displayed in Wii Settings. The app is intended for clock-related errors such as `NEWS000006`.

The app automatically:

1. Initializes the Wii network connection.
2. Resolves `conntest.nintendowifi.net`, `news.wiilink.ca`, and `fore.wiilink24.com` using bounded UDP DNS queries.
3. Obtains and validates UTC time using SNTP.
4. Sends the validated UTC time and current unadjusted hardware RTC counter to the WC24/KD time service.
5. Reopens the service, verifies its universal time, and returns to the Homebrew Channel after five seconds.

## Installation

Extract the release archive and copy its `WC24-Clock-Fix` directory to the `apps` directory on your SD card, then launch **WC24 Clock Fix** from the Homebrew Channel.

## Building

Install the devkitPro `wii-dev` toolchain, then run:

```sh
export DEVKITPRO=/opt/devkitpro
export DEVKITPPC="$DEVKITPRO/devkitPPC"
make dist
```

The ready-to-copy application is created at `dist/apps/wc24-clock-fix`.

To create the same Open Shop Channel-compatible archive used by releases:

```sh
make release-package
```

This produces `dist/release/WC24-Clock-Fix.zip` and its SHA-256 checksum. The archive contains a single `WC24-Clock-Fix` directory with `boot.dol`, `icon.png`, and `meta.xml`.

## Publishing a release

Releases are created automatically by GitHub Actions from semantic version tags:

1. Update `<version>` and `<release_date>` in `meta.xml`.
2. Commit and push the change.
3. Create and push a matching tag, for example `v1.1.0` for version `1.1.0`.

```sh
git tag v1.1.0
git push origin v1.1.0
```

The workflow rejects malformed tags and tags that do not exactly match the version in `meta.xml`. A successful run publishes `WC24-Clock-Fix.zip` and `WC24-Clock-Fix.zip.sha256` in the corresponding GitHub release. The ZIP layout is suitable for an Open Shop Channel `github_release` source followed by a `contents.move` treatment from `WC24-Clock-Fix/` to `apps/wc24-clock-fix/`.

## What it changes

The repair uses `/dev/net/kd/time` to set WC24 universal time and record the current raw hardware RTC counter as its timekeeping reference. KD derives the persistent offset used by WC24 from these values. The app reads the hardware counter but does not set it, and it does not change the date or time displayed in Wii Settings.

The update runs only after all service DNS checks, validated SNTP time, RTC access, and clock range validation succeed. DNS and SNTP have short timeouts so unavailable services cannot leave the app waiting indefinitely.

## License

This project is licensed under the MIT License.
