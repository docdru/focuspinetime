#!/bin/sh
# Makes the key that signs the bridge app, once: tools/make_signing_key.sh DIRECTORY
# Needs keytool (any Java) and, to store the key on GitHub, the gh command. Android only installs an update that is
# signed with the same key, so keep a copy of the directory in a safe place, and never put it into the repository.
set -e
umask 077
[ -n "$1" ] || { sed -n '2,4s/^# //p' "$0"; exit 1; }
mkdir -p "$1"
store="$1/focuspinetime.jks"
[ ! -e "$store" ] || { echo "$store exists already. A new key would end the updates of installed apps."; exit 1; }

KEYSTORE_PASSWORD=$(head -c 48 /dev/urandom | base64 | tr -d '/+=\n' | head -c 40)
export KEYSTORE_PASSWORD
keytool -genkeypair -keystore "$store" -storetype PKCS12 -storepass:env KEYSTORE_PASSWORD -alias focuspinetime \
  -keyalg RSA -keysize 4096 -validity 20000 -dname "CN=FocusPineTime"
printf '%s\n' "$KEYSTORE_PASSWORD" >"$1/password.txt"
base64 <"$store" | tr -d '\n' >"$1/keystore.b64"
echo "Made $store, password.txt and keystore.b64."

if gh auth status >/dev/null 2>&1; then
  repo=docdru/focuspinetime
  gh secret set FPT_KEYSTORE_B64 --repo "$repo" <"$1/keystore.b64"
  printf '%s' "$KEYSTORE_PASSWORD" | gh secret set FPT_KEYSTORE_PASSWORD --repo "$repo"
else
  echo "Now add two secrets to the repository on GitHub, under Settings, Secrets and variables, Actions:"
  echo "  FPT_KEYSTORE_B64       the content of keystore.b64"
  echo "  FPT_KEYSTORE_PASSWORD  the content of password.txt"
fi
