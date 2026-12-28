# Gore API: survivor aftermath

Include [overkill_gore_api.h](../include/overkill_gore_api.h) for the public declarations. A caller does
not need Overkill's core implementation. The export remains `overkill_gore_get_v1`; the V1 table layout
and calling convention are unchanged. Its `version` is now compatible feature revision **2**.

## Detecting support

After discovering a currently loaded host and obtaining its table, test:

```cpp
const bool handles_aftermath = api &&
    api->size >= sizeof(OverkillGoreV1) &&
    api->version >= OVERKILL_GORE_REVISION_SURVIVOR_AFTERMATH &&
    api->bite;
```

The revision constant is 2. Existing revision-1 callers and `flags = 0` keep their ABI and start getting
the repaired default aftermath automatically. No new bite flag is required. A caller that insists on
`version == 1` must accept the compatible revision rather than rejecting the table.

After a **positive** bite result from a revision-2 host, leave survivor aftermath to Overkill. Do not
schedule a competing ragdoll, recovery or flee task. Check support before the request, so such tasks
are never queued in the first place. A zero result means disabled, protected, already removed or no
contact; it is not permission to bypass Overkill's refusal with another gore implementation.

Keep discovery/reload checks and hold a temporary module reference during each exported call. A cached
table belongs to the DLL instance that supplied it; checking that a module name exists does not make a
pointer from an earlier instance safe. Calls must run on the game script thread.

## Default aftermath

Accepted cuts share the same aftermath path as Overkill's own cuts:

- Only hands/feet lost: use `SurviveHandFoot`.
- A larger arm/leg piece lost: use `SurviveLimb`.
- Living survivors enter and retain the configured injured state; other limb losses bleed out over
  `BleedOutSeconds`. `DyingState=false` uses the existing limp aftermath instead.
- `FatalCuts=false` preserves the existing policy of leaving health and fatal aftermath alone.
- Head/whole-body deaths retain the normal fatal-cut rules. `OVERKILL_BITE_KILL` explicitly requests a
  delayed death after an accepted cut, including a torso effect.
- Blood and pool settings remain the user's settings. Rejected requests and already-removed pieces
  create no new aftermath. The player, companion and story protections remain enforced.

The maintenance loop no longer drops a living injured ped simply because the game reports a dying state.
It ends on entity removal or zero health, so it does not resurrect an actual death. It also reasserts the
injured state shortly after queued cut processing, before normal periodic maintenance.

The existing 32-entry bleed-maintenance bound remains. Even when the list is full, an accepted survivor
gets the initial native injured/limp state; ongoing custom maintenance is subject to that bound, as for
normal cuts. The engine's state and visible animation still require gameplay validation.

`attacker` continues to be passed into the dismemberment request. This revision does not add new delayed
death attribution or any new burst/evisceration/blast operation. Those belong to the separate
[add-on API proposal](addon-api-proposal.md), which is design only.
