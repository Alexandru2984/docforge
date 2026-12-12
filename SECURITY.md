# Security policy

DocForge processes untrusted documents and authentication data. Do not open a
public issue that contains a working exploit, secrets, private documents or
personal data.

Report vulnerabilities privately to the administrator of the instance. Include:

- affected component and version/commit;
- a short description and impact;
- reproduction steps or a minimal synthetic fixture;
- suggested mitigation, if known.

Do not test against other users' documents, unrelated production services or
shared infrastructure. Security testing must target a DocForge-owned instance
with synthetic data.

## Supported versions

The production deployment is supported. See the
[release-readiness report](docs/release-readiness.md) for verified hardening,
remaining limitations and the tested revision.

## Scope

In scope: authentication and authorization bypass, cross-user document access,
CSRF, injection, path traversal, unsafe subprocess execution, worker escape,
upload/parser abuse, SSRF, secret exposure, signature-validation misreporting,
redaction failures.

Out of scope: denial of service through deliberately oversized uploads within
documented limits, reports requiring root access to the host, and vulnerabilities
in unrelated applications on the same VPS.
