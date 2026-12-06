# GitHub builds

Use the named entry in GitHub Actions. All builds run on standard GitHub-hosted
runners in the public repository.

| Entry | Output |
| --- | --- |
| Build Complete Armbian Firmware | ARM64 app and verified Armbian image. Choose `hardware` for the attached display and touch or `qt-base` for an image with just the app installed. |
| Build Armbian Base Image | Minimal Trixie image with the communications stack and serial first boot. |
| Build firmware from the official Armbian image | Hardware candidate or base image assembled using the published, SHA-256-pinned Armbian Trixie minimal image and its existing kernel and bootloader. |
| Build Qt Application | Standalone ARM64 Debian package, executable, ABI inventory and tests. |
| Build Armbian Kernel Packages | Armbian kernel and DTB packages for the locked current branch. |
| Validate source and hardware configuration | Workflow and script checks, pin checks, a compiled fixture overlay and firmware version/checksum checks. |

To change the wiring or LinuxFB settings, edit `config/hardware.yaml` in
GitHub, commit, then run **Build Complete Armbian Firmware**. Use the release
attached to that run after the checks pass.

The source-build lock identifies the exact Armbian framework revision, mainline
Linux tag/commit and U-Boot tag/commit. The Armbian framework locates or builds
matching packages, patches, Rockchip bootloader components and rootfs artifacts.
The official-image workflow downloads the exact release asset in `config/prebuilt.lock` and verifies its SHA-256 before modifying the target filesystem. Its own manifest records the upstream image and kernel baseline.
Qt compiles on a native ARM64 runner with a pinned Debian Trixie image digest.
The report records selected dependency versions and hashes. Debian security
repository packages can move and upstream artifact packaging or timestamps can
differ, so byte-identical rebuilds require further pinning.

The firmware build checks free disk, CPU, memory, Docker and loop allocation
before use. GitHub Actions caches compiler output by runner architecture and
locked source/config inputs. Armbian independently matches its prebuilt OCI
artifacts to its own build inputs. The image verification runs through a
read-only loop device. The release job verifies the file SHA-256 after
downloading the build artifact and publishes the same artifact as a pre-release.
If a source image build passes and publishing fails, use **Publish verified firmware
artifact** on main with the original Actions run, image artifact ID, and profile.
This publishes the validated archive from that run. When workflow files have
changed on main, the publishing job creates the tag at an authorized main commit.
The release notes and release-provenance.json record both the exact image build
commit and the commit targeted by the release tag.

[Armbian Build Framework](https://github.com/armbian/build) · [GitHub standard runner sizes](https://docs.github.com/en/actions/reference/runners/github-hosted-runners) · [GitHub Actions limits](https://docs.github.com/en/actions/reference/limits)
