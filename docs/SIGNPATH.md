# SignPath Foundation setup

This repository is prepared for free code signing through the
[SignPath Foundation](https://signpath.org) open-source program.

## 1. Publish the repository

- Create a **public** GitHub repository named `911-Drover` under your account (`SAIFontop`).
- Push this repository with the `main` branch.
- Enable two-factor authentication on GitHub.
- Create an initial release (for example `v1.0.0`). SignPath requires the project to be already
  released in the form that should be signed.

## 2. Apply to SignPath Foundation

- Apply at <https://signpath.org/apply> with the repository URL and a short description.
- Wait for approval (usually one to two weeks).

## 3. Set up SignPath.io

1. Sign in at <https://app.signpath.io>.
2. Create an organization (for example "911 Drover").
3. Add the **GitHub.com** trusted build system to the organization and link it to the project.
4. Install the [SignPath GitHub App](https://github.com/apps/signpath) on the repository.
5. Create a project:
   - slug: `911-drover`
   - build system: GitHub.com
6. Create a signing policy:
   - slug: `release-signing`
   - allow manual approval.
7. Create an artifact configuration:
   - slug: `911-drover`
   - upload `signing/artifact-configuration.xml`.
8. Create an API token for a user with submit permission.

## 4. GitHub secrets and variables

Repository → Settings → Secrets and variables → Actions.

**Secrets**

| Name | Value |
|---|---|
| `SIGNPATH_API_TOKEN` | API token created in SignPath |
| `SIGNPATH_ORGANIZATION_ID` | SignPath organization ID |

**Variables**

| Name | Value |
|---|---|
| `SIGNPATH_PROJECT_SLUG` | `911-drover` |
| `SIGNPATH_SIGNING_POLICY_SLUG` | `release-signing` |
| `SIGNPATH_ARTIFACT_CONFIGURATION_SLUG` | `911-drover` |

## 5. Produce a signed release

1. Push a tag, for example `v1.0.0`.
2. The `release` workflow builds the binaries, uploads the unsigned artifact and submits a
   signing request.
3. Approve the request in SignPath (the approver needs the Approver role).
4. The signed package is attached to the GitHub release as `911Drover-v1.0.0.zip`.

## Notes

- Signing requests are approved manually.
- The artifact configuration enforces `ProductName = 911 Drover` and `ProductVersion = <tag version>`
  on every signed binary. The workflow passes the tag version to `build.ps1` and to
  `dotnet publish`, so keep the tag format `vX.Y.Z`.
- Keep the **Code signing policy** section in `README.md` and `CODE_SIGNING.md`.
