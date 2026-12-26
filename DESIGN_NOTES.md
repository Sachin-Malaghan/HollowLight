# Design notes: difficulty and interface (3.2.0)

## What the research says

- **LIMBO** uses movement plus two actions and no tutorial text, and teaches through failure; the studio playtested
  heavily with new players. INSIDE continues that with no HUD.
  [Wikipedia](https://en.wikipedia.org/wiki/Limbo_(video_game)),
  [Carlsen at GDC Europe](https://www.gamedeveloper.com/game-platforms/gdc-europe-i-limbo-i-s-carlsen-on-making-players-your-worst-enemy-and-your-best-friend),
  [playtesting LIMBO](https://gamedeveloper.com/business/playdead-s-intense-i-limbo-i-playtesting),
  [INSIDE's level design](https://www.gamedeveloper.com/design/inside-teaching-through-level-design)
- **Easing the game for players helped retention** in a mobile field experiment with over 300,000 players.
  [Ascarza, Netzer, Runge](https://business.columbia.edu/sites/default/files-efs/citation_file_upload/ascarza_netzer_runge_2023-12-04.pdf)
- **Too hard loses players, too easy bores them**, so developers shape a curve and check it against data.
  [SayGames](https://www.pocketgamer.biz/how-saygames-uses-player-data-to-balance-difficulty-in-hybrid-puzzle-games/),
  [difficulty curves](https://www.pocketgamer.biz/difficulty-curves-find-the-right-balance-and-boost-retention-and-revenue)
- **Celeste** introduces a mechanic safely before twisting it, and offers help without shame.
  [level design](https://primedpixel.github.io/posts/lessons-ive-learnt-from-celestes-level-design/),
  [assist mode](https://www.vice.com/en/article/celeste-difficulty-assist-mode)

## What we did with it

| Finding | In EMBERHOME |
|---|---|
| Teach, then test | Levels 1-3 unchanged; the rise starts at level 4 |
| Waves, not a ramp | Danger 1 1 2 2 2 3 3 3 3 4, 2 3 3 4 4 4 4 5 5 5, 2 |
| Help those who are stuck | Hazards ease after 4, 6 and 8 falls at one cairn |
| Let the picture speak | No timer, fading embers, plain touch marks, hints only when stuck |
| Show progress | The lantern itself grows; each level's lamp lights on the road |

These numbers come from the autopilot and judgement, not from players. Real falls per level from testers should
be the next thing that changes them.
