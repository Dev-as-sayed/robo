# RBAC Test Accounts

One test account per role, created by `apps/server/src/scripts/seed-test-users.ts`.

## Accounts

| Email | Role | Scope | Purpose |
| --- | --- | --- | --- |
| `user@robo.test` | `USER` | Dhaka / Robo | Normal app user; must be blocked from `/admin` |
| `moderator@robo.test` | `MODERATOR` | Dhaka / Robo | Lists/suspends `USER` accounts; no role, scope or delete rights |
| `regional@robo.test` | `REGIONAL_BRAND_OWNER` | Dhaka / Robo | Manages `USER` and `MODERATOR` in the same region+brand only |
| `admin@robo.test` | `ADMIN` | global | Manages everyone below `ADMIN`; cannot promote to `ADMIN`/`SUPER_ADMIN` |
| `superadmin@robo.test` | `SUPER_ADMIN` | global | Full control, except self-modification and removing the last active super admin |

Passwords are generated per run and written to the path in `TEST_USER_OUTPUT`
(production server: `/root/robo-test-users.txt`, mode `600`). They are never stored in git.

## Role matrix

| Capability | USER | MODERATOR | REGIONAL_BRAND_OWNER | ADMIN | SUPER_ADMIN |
| --- | --- | --- | --- | --- | --- |
| App features (chat, tasks, documents) | yes | yes | yes | yes | yes |
| `/admin/users` | no | own `USER` only | same scope, `USER`/`MODERATOR` | all | all |
| Suspend / reactivate | no | `USER` | same scope below owner | below `ADMIN` | anyone |
| Change role | no | no | below owner, same scope | below `ADMIN` | anyone |
| Change region/brand scope | no | no | no | below `ADMIN` | anyone |
| Delete account | no | no | no | below `ADMIN` | anyone |
| Deletion requests / AI feedback | no | yes | yes | yes | yes |

Verified against the deployed API: `USER` gets `403 ROLE_REQUIRED`, moderator sees only `USER`,
regional sees `USER` + `MODERATOR`, admin and super admin see all roles.

## Create or rotate

```bash
cd apps/server
ALLOW_TEST_USERS=1 \
TEST_USER_OUTPUT=/root/robo-test-users.txt \
pnpm seed:test-users
```

Each run is an upsert and **rotates every test password**. The script refuses to run without
`ALLOW_TEST_USERS=1`.

## Notes

- These are test identities on the production database. Remove them before launch, or keep them
  suspended. Anyone with the credentials file has admin access.
- The admin router only requires `MODERATOR` for deletion requests and AI feedback review. If
  moderators should not be able to process account deletions, add a finer `requireMinimumRole`
  guard on those routes.
