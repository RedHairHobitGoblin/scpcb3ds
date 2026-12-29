# Port status

What the original (`upstream/`, v1.3.11) has and where the 3DS port stands. This list comes from diffing the original's
sounds, messages, FillRoom content and events against `source/`, not from memory.
`[x]` ported and seen working in Azahar, `[c]` coded but not yet seen working, `[ ]` missing.

## Player
- [x] Walking, sprint, stamina, crouch, blinking, injuries, blood loss
- [x] Sanity, blur, heartbeat, damage sounds, blood drips, falling-over death camera
- [c] View roll and head bob, blood loss zoom, breathing (4 levels, gas mask versions), coughing
- [c] Injuries slow you down; vest slows turning
- [x] SCP-008 from the first fever to the last scene, falling over when SCP-106 grabs you, vomiting
- [c] Forced movement by SCP-012
- [x] Footsteps in the pocket dimension
- [x] Decontamination gas
- [c] Eyedrops tearing up, SCP-1025 diseases (6) after reading, SCP-427 worn for minutes, delayed death

## Items
- [x] Pick up, drop, documents, keycards, 914 recipes
- [x] Radio, S-NAV, clipboard, wallet, SCP-1025 pages, gas mask and night vision overlays
- [x] SCP-049 tears off a hazmat suit
- [x] SCP-049 takes SCP-714 off you
- [x] Vests and hazmat suits with put-on timers, first aid x4 with timer, eyedrops x3, syringes x3, pills, cigarettes,
      420-J, badges, ticket, key, coins
- [c] Refusals when a hazmat suit, gas mask or headgear is in the way
- [x] Batteries running out in the goggles, low battery in the S-NAV, putting in a new battery
- [x] Radio: scrolling text on channels 1 to 4
- [c] Radio: code channel, static near 895 and in the pocket dimension
- [x] SCP-1048's drawings
- [c] Access code drawn on the Burnt Note and Document SCP-372
- [x] SCP-294: coins, dispensing, taking the cup, drinking, vomiting
- [c] SCP-294: exploding drinks, cup colours
- [x] SCP-914 knob and key; [c] marks left inside by ruined items

## Presentation
- [x] Font, menus, achievements with popups, checkpoint monitors
- [x] Blood and corrosion decals, smoke, light glows, infection overlay
- [c] Bullet holes, blood spray, light flash
- [x] Security cameras and monitors, clickable office screens
- [c] SCP-895 feed, SCP-079 broadcasts
- [x] Loading screens, options, ending screens
- [x] Zone, chase and room music, ambience, announcements: every sound the game asks for exists (checked in a log, not by ear)
- [x] Guards turning their head to look at you and tilting their aim; arrow icons on levers
- [c] Arrow icon on SCP-914's knob and key

## Game
- [x] Named saves, saving and loading with creatures, map seeds, console
- [x] Overlap check for large rooms (`PreventRoomOverlap`) with a re-roll for the rest: none left in 300 generated maps
- [x] Safe, Euclid and Keter with their save rules, permadeath
- [c] Custom difficulty in play
- [c] Random events picked as in the original (one 682 roar, one 106 victim / sinkhole pair, coffin)

## NPCs
- [x] Models, shading, sizes and facing of every creature
- [x] 066, statue, guards, Class-D, clerk
- [x] 173, 106, 096, 049, 939, zombies and the 008 surgeon: behaviour rewritten for v1.3 after the original
- [x] 966, 372, 513-1, 1048, 1048-A, 035, 860-2 and 1499-1 in motion
- [x] MTF: voice lines, announcements, camera check, shooting, containing 173
- [c] MTF fighting 106 / 049 / 096
- [x] 096 tearing open the elevator, 106 corrosion, Apache helicopters
- [c] 966 insomnia messages

## Events
- [x] All 68 events of one test map run without a crash; 27 interactive spots
- [x] Intro, alarm room, Gate A with 106 loose and contained, Gate B ending B3
- [x] Forest, tunnels, dimension 1499, SCP-1162, pocket dimension
- [x] Gate B ending B2 with the warheads
- [x] Waking up as an SCP-049-2 after SCP-049 catches you in its own chamber
- [x] SCP-205 and SCP-1123

## Not ported on purpose
- `room2test1074` is disabled in the original. FPS, resolution and mouse options don't apply to a 3DS.
