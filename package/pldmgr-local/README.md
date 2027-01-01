# Elf Bucket — Payload Manager local slot (prepared, NOT uploaded)

Copy the `elf-bucket/` folder to the PS5 as:

```
/data/pldmgr/payloads/local/elf-bucket/elf-bucket.elf
/data/pldmgr/payloads/local/elf-bucket/meta.json
```

That is the pldmgr local-slot format (schema 2, kind `local`, verified
against itsPLK/ps5-payload-manager `src/slot.c`): Payload Manager then
lists Elf Bucket as a clickable payload. Clicking it starts the ELF,
which binds port 8717 and opens the PS5/TV browser at
`http://127.0.0.1:8717/` itself (sceSystemServiceLaunchWebBrowser,
the Payload Manager pattern). Clicking again while it is already
running just re-opens the TV browser at the live instance.

Do not upload/copy this to the PS5 without the user's explicit gas.
Local slots carry no icon in meta.json (icons come from repo catalogs);
the entry shows with Payload Manager's default/local presentation.
A home Media tile (ViceTuner-style deeplinkUri) is a separate,
filesystem-writing step that needs its own user decision.
