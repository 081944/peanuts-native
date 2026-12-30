# Local release signing

Dedicated game builds use `python scripts/build_game_apk.py --game <title ID> --release`.
They produce `android/games/<title ID>/out/<slug>-release.apk`, with debugging disabled
and `NX_RELEASE` enabled. Development APKs remain separate outputs.

Release builds, including direct Gradle builds with `-PnxRelease=true`, read the local
project identity from `.local/signing/release.json` when no signing environment variables
are set. The file has these fields:

```json
{
  "store_file": "release.jks",
  "key_alias": "release-alias",
  "store_password": "local-secret"
}
```

`store_file` is relative to the configuration's directory. The key password must match
the store password. `.local/signing/` is excluded from Git; never commit or distribute
the keystore or configuration. Back up both files together in a private location:
future APK updates require the same signing identity. Creating a replacement key
does not allow updating applications signed with the previous key.

The explicit environment variables `NX_SIGN_STORE`, `NX_SIGN_ALIAS` and `NX_SIGN_PASS`
override this configuration as a set. If any is present, all three are required;
partial environment configuration never mixes with project credentials.

A release APK using a new key cannot update an installed debug APK signed by the
Android development key, even when their package IDs match. Keep a backup of app
settings before replacing that installation; portable game files and saves stay in
the game folder. Verify an artifact using Android SDK `apksigner verify --verbose
--print-certs <apk>` and inspect its application flags with `aapt dump badging <apk>`.
