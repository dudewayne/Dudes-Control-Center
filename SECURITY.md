# Security policy

Dudes Control Center runs root daemons, a polkit helper and two kernel modules, and it controls the fans of your notebook. Please report security problems privately, so they can be fixed before they are public.

## Reporting a vulnerability

Use GitHub's private vulnerability reporting: open the [Security tab](https://github.com/dudewayne/Dudes-Control-Center/security) and click **Report a vulnerability** (or go straight to the [form](https://github.com/dudewayne/Dudes-Control-Center/security/advisories/new)). Only the maintainer sees the report.

**Please do not open a public issue** for a security problem.

Helpful in a report:

- the version (the *Version:* line of `dcc-fan-cli --report`, or `dpkg -l dudes-control-center`)
- which part is affected and how to reproduce it
- what an attacker can do with it, and which access they need first (for example: any local user, a member of the `dudes-control-center` group)

## What counts

Anything that lets someone do more than they should, for example:

- a local user, or a member of the `dudes-control-center` group, gaining root or acting on other users' files through the daemons, the polkit helper or the package scripts
- memory safety bugs in the daemons or the kernel modules (`dcc_fan`, `ite_829x`)
- ways to make the fan control unsafe: fans stopped or held low while the CPU or GPU overheats, or the fail-safe switched off

Ordinary bugs, hardware that is not supported, and wishes are welcome as normal [issues](https://github.com/dudewayne/Dudes-Control-Center/issues).

## Supported versions

Only the latest release gets security fixes. Please check that the problem still exists in it.

## What happens next

You get an answer in the report, usually within a few days. Once a fix is released, the advisory is published, with credit to you if you want.
