# Sources for the numbers in the README

Each source file holds a saved page or excerpt, with its URL on the first line. Fetched 3 Dec 2026.

| Number used | Source | Saved copy |
| --- | --- | --- |
| 22 powered wheelchair tipping reports received in 2018. The UK medicines regulator counted voluntary reports tagged as a tip or containing tipping terms. | Medicines & Healthcare products Regulatory Agency, response to FOI 23/961, Table 2a. [Published table](https://assets.publishing.service.gov.uk/media/668d3fdc4a94d44125d9cf93/FOI_23_961_final_redaction.pdf#page=2) | [Saved table excerpt](mhra-2024-powered-wheelchair-tipping.txt) |
| 40 % of power wheelchair patients find steering and maneuvering difficult or impossible (200 clinicians surveyed, all control types) | Fehr, Langbein and Skaar, J Rehabil Res Dev 2000. https://pubmed.ncbi.nlm.nih.gov/10917267/ | [fehr-2000-abstract.txt](fehr-2000-abstract.txt) |
| 262 adult EPW users surveyed; Multiple Sclerosis 28.3 %; 94.6 % hand joystick; 28.0 % reported an accident or mishap. Quote: "Postal survey of users of a regional NHS wheelchair service using a purpose-designed questionnaire (n = 262, ≥18 years old)." and "Largest diagnostic groups: Multiple Sclerosis 28.3%, Cerebral Palsy 13.8% and Spinal Cord Injury 11.7%. Control device types 94.6% hand joystick" and "28.0% reported an accident or mishap." | Dolan and Henderson, Disabil Rehabil Assist Technol 2017 Aug;12(6):618 to 624, abstract. https://pubmed.ncbi.nlm.nih.gov/27434381/ | [dolan-2017-abstract.txt](dolan-2017-abstract.txt) |
| Tremor in multiple sclerosis 12.5 % to 68.9 %. Quote: "The prevalence of tremor in the multiple sclerosis (MS) population among studies ranged widely, between 12.5% and 68.9%." and "The most common tremor subtype was action tremor. Upper extremities were the most common site involved" | Luitel and others, Tremor Other Hyperkinet Mov 2023 Sep 13;13:34, systematic review of nine studies, abstract. https://pubmed.ncbi.nlm.nih.gov/37719089/ | [luitel-2023-abstract.txt](luitel-2023-abstract.txt) |
| Adaptive tremor filter gave no gain in a virtual wheelchair driving task. Quote: "Although the WFLC filter did not improve driving performance in this study, the IJ without a filter yielded better results than the conventional MSJ" | Dicianno and others, J Rehabil Res Dev 2009;46(2):269-75, pilot study, abstract. https://pubmed.ncbi.nlm.nih.gov/19533540/ | [dicianno-2009-abstract.txt](dicianno-2009-abstract.txt) |
| 815 mm minimum clear width of a door | 2010 ADA Standards, section 404.2.3. https://www.access-board.gov/ada/chapter/ch04/ | [ada-404-2-3.txt](ada-404-2-3.txt) |
| Passes per 100 at 815 mm, Travel against Room | Our own host replay | [t4-door-profile-after.txt](../../src/filter/t4-door-profile-after.txt) |
| 2.0 m/s world speed equals the higher nominal speed of 7.2 km/h | Ottobock 490E163 user manual, page 48. “7.2 km/h (4.4 mph)” | [Speed](ottobock-490e163-speed.txt) |
| 1.66 m/s² assumed braking, rounded down from about 1.67 m/s² | Ottobock 490E163 user manual, page 48. “At 7.2 km/h (4.4 mph): 1,200 mm (47.2") – on level surfaces” | [Braking](ottobock-490e163-braking.txt) |
| 5 mm spread for the simulated drop range error | STMicroelectronics VL53L1X data sheet, page 10, Figure 6. “STDEV (1 sigma) = 5 mm” | [Sensor repeatability](st-vl53l1x-noise.txt) |

Not used: the same survey team's 2016 conference poster reports a share of users who named hand or upper limb tremor as affecting their control. Its host answered HTTP 403 behind a bot check to every automated fetch on 3 Dec 2026 and no archived copy exists, so the figure was not read and is not quoted. No source read gives the share of power wheelchair users who have tremor directly; the two rows above are a survey of one service and a review of tremor in its largest diagnosis.

## QNX abilities

[QNX 8.0 `procmgr_ability()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/p/procmgr_ability.html)

- `EOK`: “The abilities were successfully modified.” The listed errors are `E2BIG`, `EINVAL`, `ENXIO` and `EPERM`.
- `PROCMGR_AOP_LOCK`: “Lock the current ability so that no further changes to it can be made.”
- `EPERM`: “A process tried to change a locked ability and procnto was run with the -b~l option.” With the default setting, a call can report success even when it leaves a locked ability alone. T6 checks the controlled actions directly.
- `PROCMGR_AOP_SUBRANGE`: “Restrict the feature to set its parameter to a certain subrange in the specified domain(s).” “Follow the ability entry in the function's parameter list with two uint64_t arguments that give the lower and upper bounds of the subrange.” “You must have the PROCMGR_AID_ABLE_PRIV ability enabled to do this for privileged abilities.” “You must still have the PROCMGR_AOP_ALLOW flag set for the ability in the domain in order to successfully use the feature.”
- Example: `PROCMGR_ADN_NONROOT|PROCMGR_AOP_SUBRANGE|PROCMGR_AOP_LOCK|PROCMGR_AID_SPAWN_SETUID, (uint64_t)10000, ~(uint64_t)0,`
- The function “lets a process start running as root, set the abilities it needs, and then change its group and user IDs”.

[QNX 8.0 Abilities Reference](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.security.system/topic/manual/abilities_reference.html)

- `priority` controls attempts “to change its priority to one that's above the maximum allowed for unprivileged processes”. “The maximum unprivileged priority is usually 63, but is governed by the -P option to procnto.” Subrange: “Allowable priorities”.
- `signal`: “Send signals to a process with a different real or effective user ID”. Subrange: “Allowable signals”.

The `-A` entry from `use on` on the QNX 8.0 guest:

```text
-A ability-spec  Specify an ability to be allowed or disallowed, a
                 comma-separated list of:
                 - ability name, e.g., setuid for PROCMGR_AID_SETUID
                 - able=string or able=numeric_ID to specify a dynamic
                   ability. If you specify a string, the utility calls
                   procmgr_ability_lookup() to determine the ability
                   ID.
                 - "allow" or "deny"
                 - "lock" to prevent the process from changing the ability
                 - "root", "nonroot", or "all" to specify the applicable domain
                 - "inherit" or "noinherit"
                 The ability-spec may be followed by a colon and a
                 comma-separated list of subranges, of one of the following
                 forms:
                 - two numbers separated by a hyphen (e.g., 4-27)
                 - one number followed by a hyphen, e.g., "4-" indicates 4 and
                   all values greater
                 - a single number, e.g., "4" indicates 4 only
                 Multiple -A options can be specified.
                 If allow/deny/lock/root/nonroot/all are specified without an
                 ability name, they apply to all abilities not specifically
                 mentioned in another -A option.
```

The stock guest accepted priority 21 before the change. With the locked
`priority:1-20` range in the launcher, the same scheduler call returned `EPERM`
and the thread stayed at priority 20. The permission probe opens the guard path
before the guard takes its exclusive handle. The signal probe then runs against
the live guard under the same launch rules. See [before](../../tests/target/t6-policy-before.txt)
and [after](../../tests/target/t6-policy-after.txt).
