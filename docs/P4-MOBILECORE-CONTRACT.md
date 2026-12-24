# P4 MobileCore contract audit

Last checked: 2026-12-24 (Asia/Shanghai)

## Scope and conclusion

This records only publicly observable MobileCore contracts. It does not claim
that Apotheosis is registered as an OAuth client, that a callback is approved,
or that live bookmark synchronization works.

The public OpenAPI document and the shipped MobileCore Store client establish
the shape of the authorization and sync APIs. They do **not** establish the
Apotheosis client registration, redirect URI allowlist, sync response schema,
conflict semantics, or server-side bookmark partition policy. Those are the
remaining P4 blockers.

## Primary public sources

- OpenAPI: <https://api.mobilecore.win/openapi/v1.json>
  - Title: `MobileCore Store API`
  - Version: `v1-beta`
  - OpenAPI: `3.1.1`
- Public help: <https://store.wpbase.org/Help>
- Public store client:
  <https://store.wpbase.org/Client/796cdc61-d764-431c-9e04-8fac386c62d2/download>
  - Package: `MobileCore.Store_1.0.0.20_ARM.appx`
  - SHA-256 is published in the archive's `SHA256SUMS.txt`.
- Discovery document:
  <https://api.mobilecore.win/.well-known/mobilecore/v1>

The API host currently presents a certificate for `api.mobilecore.win`; the
bare `mobilecore.win` hostname is not the API origin. The public store redirects
web login to the API OAuth endpoint.

## Verified authorization contract

The public web login redirects to:

```text
GET https://api.mobilecore.win/api/v2/oauth/authorize
  ?response_type=code
  &client_id=mobilecore-web
  &redirect_uri=https%3A%2F%2Fstore.wpbase.org%2Fauth%2Fcallback
  &state=<random>
  &code_challenge=<S256>
  &code_challenge_method=S256
  &scope=profile.read%20offline_access
```

The shipped native store client contains the corresponding public-client
values:

```text
client_id=mobilecore-store-uwp
redirect_uri=mobilecoreauth://auth/callback
scope=profile.read offline_access
```

Its package manifest declares the `mobilecoreauth` protocol. The client also
contains the token exchange, refresh, userinfo, and revoke request formats:

```text
POST /api/v2/oauth/token
  grant_type=authorization_code
  code=<code>
  redirect_uri=<registered redirect>
  code_verifier=<verifier>
  client_id=<registered public client>

POST /api/v2/oauth/token
  grant_type=refresh_token
  refresh_token=<refresh token>
  client_id=<registered public client>

GET /api/v2/oauth/userinfo
Authorization: Bearer <access token>

POST /api/v2/oauth/revoke
  token=<token>
  client_id=<registered public client>
  token_type_hint=<access_token|refresh_token>
```

The discovery document identifies the same API origin for OAuth, Account,
Social, Store, Activity, Storage, Sync, and Updates.

## Verified sync request contract

The OpenAPI document defines:

```text
POST /api/v1/sync
Authorization: Bearer <access token>
Content-Type: application/json
```

Request schema:

```json
{
  "deviceId": "uuid",
  "deviceName": "string",
  "cursor": "int64",
  "changes": [
    {
      "mutationId": "uuid",
      "kind": "string",
      "key": "string",
      "baseVersion": "int64",
      "value": "string|null",
      "origin": "string|null"
    }
  ]
}
```

Additional verified endpoints:

```text
GET    /api/v1/sync/devices
DELETE /api/v1/sync/devices/{deviceId}
GET    /api/v1/me
POST   /auth/logout
POST   /auth/logout-all
```

The native client uses `mobilecore-sync-` as its sync partition prefix and
contains explicit guards against syncing passwords, tokens, cookies, secrets,
credentials, bearer/authorization values, API keys, private keys, and sessions.
It also requires an explicit opt-in before library or preference sync.

## Not yet verified

1. An Apotheosis-owned OAuth `client_id` and approved redirect URI. The
   `mobilecore-web` and `mobilecore-store-uwp` registrations belong to the store
   and must not be reused by Apotheosis.
2. The successful token response field set and expiry/refresh behavior for a new
   Apotheosis registration.
3. The `/api/v1/sync` success response schema, including the next cursor,
   accepted/rejected changes, conflicts, and server versions.
4. Allowed `kind` values and key namespaces for bookmarks, including whether a
   dedicated `bookmarks` partition is permitted or a server change is required.
5. Conflict resolution rules and whether `baseVersion` is per key, per record,
   or global to the partition.
6. Tombstone representation, retention, device revocation behavior, and
   account-switch cleanup semantics.
7. Whether Microsoft/Google account linking is exposed to third-party clients
   and which OAuth scopes are required.

## Required maintainer action

Register a public OAuth client for Apotheosis with PKCE and no client secret:

```text
client_id: apotheosis
redirect_uri: apotheosis://auth/callback
scopes: profile.read offline_access
```

If the server requires a different redirect scheme or an additional sync
scope, provide the exact registered values. Also provide a sanitized success
response for `/api/v1/sync` and the allowed bookmark `kind`/key namespace.

Until those values are supplied, Apotheosis must keep cloud sync disabled and
must not present a fake signed-in or synchronized state.

## Safe implementation boundary

The local `BookmarkStore` already provides stable IDs, revisions, tombstones,
bounded JSON, and atomic persistence. A future adapter can map local bookmark
mutations to `SyncChange` only after the response/conflict contract is known.
No OAuth token, cookie, password, private-browsing data, or web login session
may be placed in sync values.
