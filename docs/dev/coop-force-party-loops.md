# Co-op Force power party loops

The retail KOTOR II `k_inc_force` implementation hard-codes a bound of three in 29 party-enumeration loops in `k_sp1_generic`. Co-op spell routines expose the caster, normal NPC companions and connected own-character guests as a spell-only group; campaign party slots remain unchanged.

`expandForcePartyProgram` expands those bounds to this group's size at impact time. It clones the parsed program, keeps every instruction offset and all other bytecode unchanged, and caches the clone per source program and group size. It does not install an Override script or redistribute extracted game assets.

Compatibility guard: only `k_sp1_generic` / `k2:k_sp1_generic`, original encoded length 95077, FNV-1a-64 3f45caaa1fddade1. A modified or unrecognised program is left untouched. Damage values, durations, targeting conditions and distances are not changed. Stock-script recognition is a compatibility check, not an authentication mechanism.

Verification (20 November 2026):
- Real isolated Story+ host and guest, plus Atton and Kreia: Heal (28), Force Valor (22), and Battle Meditation (138) affected all four allies when cast by either player. Logs: workspace `EngineEvaluation/reports/expanded-group-live.jsonl`.
- Fake-network server regression: eight player characters and two NPC companions are enumerated once, for host and guest casters; the normal campaign party remains three.
- Optional retail-bytecode integration test: set FORCEBOND_TEST_FORCE_NCS to a locally extracted retail k_sp1_generic.ncs. Sizes 4, 8 and 10 change exactly 29 constant payload bytes; instruction addresses, source bytecode, and all other values remain intact. Modified programs are not patched.
- 306 focused regression tests passed with that integration test enabled.

Not yet verified: eight separate real game clients, every individual Force power, all live distance/immunity/death cases, and save/load during a pending cast. Unknown or modded Force scripts retain their own party limits.
## Combat power audit (20 November 2026)

The isolated real engine host and guest in Story+ completed 66 primary casts: each of these 33 powers was cast once by each player:

4, 7, 9, 11, 12, 13, 15, 16, 19, 23, 25, 26, 27, 29, 30, 31, 32, 35, 38, 43, 44, 45, 46, 47, 48, 49, 50, 153, 154, 155, 159, 160, 161.

Evidence: workspace `EngineEvaluation/reports/combat-power-verified-audit-summary.json` and its full JSONL trace. The driver waits for the caster's lastForcePower to match the requested spell, rather than treating command acceptance as execution. All 66 requests were accepted, every target appeared in the guest replica, and no animation mismatch was recorded for persistent status effects in this pass.

Test controls: fresh target per cast; preserved race, level, saves and immunities; enlarged HP pool and disabled NPC event scripts through the optional `spawncreature <template> <id> dummy` development command. This prevents ordinary NPC attacks, healing and corpse removal from contaminating the measurement. Auto-combat was off. Tests use the normal host action / guest command path, not a full manual HUD run.

Measured outcomes included lightning damage; stun/stasis/fear/choke/slow and poison effects; droid disable animations; push/wave/whirlwind effects; drain-life damage; removal of a pre-applied Force Aura by Suppression and Breach; lightsaber-throw damage with an equipped saber; and Force drain on a Jedi with 40 FP. On guest Improved Drain Force the normal branch changed 40 FP to 20; a successful save in the main pass changed it to 30. Master Drain changed 40 to 10 for both casters.

Guest Disable Droid and Destroy Droid initially hit their saving-throw branches (reduced damage, no disable). A subsequent probe-droid test verified the successful disabled branch too. Those normal saves were not bypassed or removed.

No new general activation/synchronisation defect was established in this batch. Do not describe it as every power or every original-game scenario being verified. Visual fidelity, audio, resistance/immune combinations, multi-target geometry and ongoing NPC combat still need separate acceptance. Revitalise, mind-control/trick powers and the remaining personal-power families have not been comprehensively checked.