# EMBERHOME — making money, and the next updates (plan, nothing here is built)

Written 2026-12-15. **No ads are in the game.** The store listing, website and privacy policy all say "no ads,
no tracking, no purchases". Anything below changes those promises, so it is a decision for later, not a default.

## The honest starting point

- The game's identity is quiet and moody. Ads that interrupt it cost reviews, and reviews decide whether anyone
  finds a free game on Google Play. So: **few ads, always the player's choice or at a natural pause.**
- Expect small numbers at first. Rewarded video on mobile pays very roughly a few US cents to a few tens of cents
  per view depending on the country, and a small indie game gets a few thousand views a month at best until it
  has real installs. It's a top-up, not a salary. The thing that grows income is installs and retention.

## What would fit this game (in order of preference)

1. **Rewarded video, always optional** — the player taps a button and watches ~30 s for something they want:
   - *Second chance:* after the 5th fall in a row on one cairn, offer "a lantern's worth of light": the hazards
     nearest the player pause for 10 s. (Never required; the level stays completable without it.)
   - *Hint:* shows the next step of a puzzle (the top-right script line, extended).
   - *Ember finder:* shows where the level's missing embers are for 20 s.
   - *Double the dust:* nothing for now; see "Currency" below.
2. **Interstitial between levels — rarely.** One full-screen ad after a level is cleared, at most every 3rd level,
   never in the first 5 levels, never after a death, never mid-play. Skip entirely for anyone who bought "Remove ads".
3. **No banners.** They sit on the controls and spoil the picture.

## A one-time purchase beats more ads

- **"Support the lantern" — Remove ads, ~$2.99** (price per region). Removes interstitials; rewarded stays available
  but optional. Players who like the game usually prefer paying once to watching ads, and it fits the tone.
- Optional later: **Chapter packs** (extra chapters as paid DLC) — only once there are 20+ more stages.
- Do **not** sell lives or time: it makes a puzzle game feel cheap.

## How it would be built (so we know the size of the job)

1. **SDK:** Google AdMob via the Unreal AdMob plugin (Android `bSupportAdMob`; the project turned it off for the
   first release to keep the manifest clean). Needs the AdMob app ID and unit IDs (created in the AdMob console,
   under the Brainrot / ElectricGorilla Google account).
2. **Billing:** Google Play Billing for the one-time purchase (`bSupportsInAppPurchasing` was disabled too).
3. **Consent:** Google's User Messaging Platform (UMP) consent form is mandatory for EEA/UK users; without consent only
   non-personalised ads. Add a "Privacy options" button in Settings.
4. **Code:** one `IAdService` in the Game layer (`ShowRewarded(Reason, Callback)`, `ShowInterstitial()`, `IsRemoved()`),
   a Settings row "REMOVE ADS", and a few "watch" buttons. The sim does not change. ~2-3 days of work plus testing
   on a device with *test ad unit IDs only* (clicking your own live ads gets an AdMob account banned).
5. **Play Console and website changes, all required before release:**
   - Store listing: change "no ads" to "contains ads" (Play Console → Store presence → store settings → ads declaration).
   - **Data safety form:** ads collect the advertising ID and device data → update "No data collected".
   - **Privacy policy** (`Website/privacy.html`): name AdMob and what it collects; mention the consent form.
   - **Target audience:** keep 13+ (or older). A game aimed at children under 13 has far stricter ad rules and would
     need a families-certified ad setup. Don't change the audience to include kids when ads arrive.
   - **Content rating:** answer the questionnaire again (ads and purchases are asked about).
   - **Advertising ID permission** in the manifest, and the "Ads" label on the listing.
   - Tell the closed-test/production testers nothing; just release as a normal update.
6. **Alternatives to AdMob** (more fill, a bit more work): AppLovin MAX or Unity LevelPlay as a mediation layer
   over AdMob. Worth it only once there are thousands of daily players.

## Order I'd do it in (each is one update; ship, watch the numbers, then decide on the next)

| Update | What | Why first |
|---|---|---|
| 3.1 (this one) | Resume where you stopped, better touch, medals, death sounds | Retention first: nothing to monetise without players who come back |
| 3.2 | More reasons to return: **daily challenge** (a fixed-seed run of a hard level with one set of hazards removed, one attempt a day), a streak counter, share button ("I brought the light home in 4:12") | Retention and free marketing |
| 3.3 | **Chapter III** (ten more levels: ice, a bell tower, a library, a lighthouse...) and a new creature | Content is what makes people tell friends |
| 3.4 | Reviews prompt (Play in-app review after the 3rd cleared level, once) | Rating drives discovery |
| 4.0 | **Ads + Remove ads purchase** as above, with the policy/Play Console changes | Only when there are players to show them to; and rated 4.3+ so ads don't tank it |
| later | **iOS** (needs a Mac, an Apple developer account, ~US$99/year), more languages (Hindi, Spanish, Portuguese first: small text, all in code) | Doubles the audience |

## Things to measure before turning ads on

- Day-1 / day-7 retention (Play Console → Statistics → Retention). If day-1 is under ~25%, fix the game, not ads.
- How far players get (where do they stop? Console doesn't show it; add an anonymous "level reached" counter only
  *with consent*, or read it from the review text).
- Rating and the share of 1-star reviews that mention ads, after launch.

## Rules I'll follow when we get there

- Never show an ad during a level, a fall, a cutscene or the first 5 minutes.
- Never block progress behind an ad.
- Test ads only in a debug build with Google's test unit IDs.
- Keep a way to turn ads off with a single purchase, restorable on a new phone.
