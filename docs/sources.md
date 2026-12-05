# Sources and evidence scope

Manufacturer references, operator rules and gameplay recordings used to document the game. US and Las Vegas evidence is primary; Québec material supplies regional comparisons rather than a US pay-program specification. Rules and pay programs vary by region and cabinet configuration.

## Public primary references

| Reference | Information |
|---|---|
| [Aristocrat US Phoenix Link / Confucius Say](https://www.aristocratgaming.com/us/games/us-phoenix-link) | Twin Spins, Hold & Spin, scaling named jackpots and a Phoenix collection feature |
| [Aristocrat Australia Phoenix Link](https://www.aristocratgaming.com/aus/games/aus-phoenix-link) | Regional description of paired 1+2 / 4+5 reels and Double/Triple Phoenix mechanics |
| [Loto-Québec official rules PDF](https://casinos.lotoquebec.com/dam/jcr:4add9be1-336a-4efc-b4c9-e41696b876b2/Phoenix%20Link%20Confucius%20Say.pdf) | Four-page regional rule description, software 1.01-69279 |
| [Royal River Casino feature description](https://www.royalrivercasino.com/blog/new-slot-feature-phoenix-link-brings-the-fire) | Operator description of the four themes, six-game scatter entry and the mystery feature |
| [Maryland October 2024 listing](https://www.mdgaming.com/wp-content/uploads/2024/10/Commission-Spreadsheet-October-2024-Final.pdf) | Listing context for a named/versioned game |
| [M5Stack StickS3 documentation](https://docs.m5stack.com/en/core/StickS3) | Hardware, download-mode procedure and speaker power notes |
| [Espressif ESP32-S3 random API, IDF 4.4.7](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32s3/api-reference/system/random.html) | Conditions for hardware entropy in the pinned-generation platform |
| [Nevada Technical Standard 1](https://www.gaming.nv.gov/siteassets/content/regs/technical-standard-1.pdf) | CSPRNG definition and software-RNG testing branch for approvals from January 1, 2027 |
| [Nevada Regulation 14](https://www.gaming.nv.gov/contentassets/d6342a488e944e6aa02337fa9d3c94e5/regulation-14-as-of-08-26.pdf) | Per-wager theoretical return floor and accurate rules/outcome displays |
| [GLI-11 Gaming Devices v3.0](https://gaminglabs.com/wp-content/uploads/2018/09/GLI-11-Gaming-Devices-V3-0.pdf) | RNG outcome integrity and restrictions on adaptive payout compensation and substituted results |
| [NIST statistical-test scope](https://www.nist.gov/publications/statistical-test-suite-random-and-pseudorandom-number-generators-cryptographic) | Recognized test methodology and its limits |
| [MbedTLS random-data guide](https://mbed-tls.readthedocs.io/en/latest/kb/how-to/add-a-random-generator/) | CTR_DRBG setup and prediction-resistant reseeding |
| [PlatformIO installation](https://docs.platformio.org/en/stable/core/installation/index.html) | Development environment setup |

The Québec program 1.01-69279 specifies separate Base/Free paytables, wager-specific counters, revival and queued meter Holds. Its Free retriggers award six additional games; the implemented US profile awards three. Phoenix prize rules also vary by version.

## Scoped first-hand footage

Gameplay recordings are indexed below by the features, prices and configurations they show.

| Recording | Scope used in this guide/source |
|---|---|
| [mBcjPK63KW4](https://www.youtube.com/watch?v=mBcjPK63KW4) | Recorded Palms denomination/line/BET deck; $1 PLAY 10 control is visible; its selectable paid row uses the family adaptation documented in the wager guide |
| [HzpqxpE-Ht8](https://www.youtube.com/watch?v=HzpqxpE-Ht8) | Multiple Phoenix Link themes; Confucius segments provide theme-specific references |
| [5BUJOWxIBN4 near 10:10](https://www.youtube.com/watch?v=5BUJOWxIBN4&t=610s) | Initial three-Wisdom announcement, START/Twin transition and lower-WIN timing at its visible configuration |
| [3pfZnZUWGhI](https://www.youtube.com/watch?v=3pfZnZUWGhI) | Wisdom entries, active Twin audio and scoped 2¢/50/3× Bell/King Base prices; meter entry around 22:10 |
| [hmyKdYjMjAQ at 8:29](https://www.youtube.com/watch?v=hmyKdYjMjAQ&t=509s) | New queued meter Hold begins empty after the preceding feature |
| [hmyKdYjMjAQ at 25:40](https://www.youtube.com/watch?v=hmyKdYjMjAQ&t=1540s) | Twin symbol stops can carry different Phoenix amounts/prizes |
| [mQZbc-_wjO4](https://www.youtube.com/watch?v=mQZbc-_wjO4) | Target US Free/Hold observations and visible meter increments/wager switching |
| [YoyplGW4DPM](https://www.youtube.com/watch?v=YoyplGW4DPM) | Cannery original Confucius footage: scoped 100-line markers/prices and separate funded-Base recording groups; program identity remains unknown |
| [YfbaaFXhln0](https://www.youtube.com/watch?v=YfbaaFXhln0) | Scoped 50¢/25/1× line chart, prices and Free/collection sequences; no blanket extension to every profile |
| [wO4wC7v3Ouw](https://www.youtube.com/watch?v=wO4wC7v3Ouw) | Chronological raw-board audit across four visible wager profiles; current 10¢/25/1× King/Book Base prices are scoped to native Line 11/Line 22 captions |
| [GclIM2tutCg](https://www.youtube.com/watch?v=GclIM2tutCg) | Scoped Base prices and numbered 50-line geometry at the filmed configurations; remaining chart and Wild-bearing effective-price limits stay explicit |
| [Zfc-LBjwXQA](https://www.youtube.com/watch?v=Zfc-LBjwXQA) | Current source-scoped Bell/Jack/Queen Base prices at 10¢/100/1× |
| [nmcPHvRQYDE near 1:45](https://www.youtube.com/watch?v=nmcPHvRQYDE&t=105s) | Direct Confucius 10¢/50/1× Base Line22 endpoints/divider path and three-Jack caption5; publisher Las Vegas label, exact property/program unknown |
| [qQ4gPanpkdU near 1:27](https://www.youtube.com/watch?v=qQ4gPanpkdU&t=87s) | Feature celebration music reference |

Price annotations remain next to their exact branches in the [Engine](../firmware/src/phoenix_engine.h). The [compiled tables](payouts.md) record what the software does, including unresolved local fallback values. A visible payout establishes a price at its observed context; it does not estimate the event's underlying probability.

## Recorded Mini and Minor prices

The [DG Production recording](https://www.youtube.com/watch?v=nJhRBm39t34) shows Confucius Say at **1¢ / 50 lines / 5×**, a **$2.50 spin**. At that exact configuration, two independent collection totals identify **Mini $10**: [8:52](https://www.youtube.com/watch?v=nJhRBm39t34&t=532s) collects $40 in numeric prizes plus one Mini for $50; [13:45](https://www.youtube.com/watch?v=nJhRBm39t34&t=825s) collects $217.50 plus a Double Mini for $237.50. The [6:35 board](https://www.youtube.com/watch?v=nJhRBm39t34&t=395s) pays $130 from $40 in numeric values, four Mini units and one Minor, identifying **Minor $50**. Credit changes reconcile those totals.

The simulator applies these two prices only to that wager. Other configurations, prize frequencies and counter-trigger laws are unchanged. The uploader labels the session Las Vegas; the exact property, software and pay program remain unknown. An outcome-selected upload can qualify visible prices without supplying unbiased bonus-frequency or RTP estimates.

## Unrecovered original data

The original joint reel/stop law, virtual weights, full pay programs, prize/multiplier schedules, property RTP settings, meter hazard/reset weights and complete original graphics/audio banks remain unrecovered. Aggregate denomination returns cannot identify them. See [math](math-and-evidence.md), [graphics](graphics.md) and [audio](audio.md) for the practical consequences.

## Documentation media

Included media comes from the simulator with demonstration credits. Scripted gallery fixtures and live-session previews are identified by their [provenance](gallery-manifest.json), version, dimensions and hashes. Third-party attribution is in [attribution](attribution.md).

The [HandpayAday Phoenix Link recording](https://www.youtube.com/watch?v=s9EJCIFnh8g) shows the moving fire fringe around the stationary jackpot-topper lettering. The small-screen title effect is reconstructed in code; video frames are not shipped as textures.

The [Palms Confucius Say recording](https://www.youtube.com/watch?v=mBcjPK63KW4) and [General Tso denomination checks](https://www.youtube.com/watch?v=iQ6VfmPqavM) show retained boards during unfunded wager checks and separate displays by denomination. The latter is family corroboration. The simulator keeps the last settled display per denomination; fresh unplayed displays use an explicitly unpaid cosmetic arrangement.

## Recorded counter and queued-feature behavior

In the same [1¢ / 50-line / 5× recording at 7:54](https://www.youtube.com/watch?v=nJhRBm39t34&t=474s), a seven-Phoenix natural Hold and a separate meter award are both owed. The [queued Hold starts empty](https://www.youtube.com/watch?v=nJhRBm39t34&t=546s), and [another meter award queues during it](https://www.youtube.com/watch?v=nJhRBm39t34&t=558s). Visible endpoint readings agree with new arrivals counting once: 122 + 6 = 128; 159 + 12 = 171; and 171 + 14 = 185. Those observations support the implemented queue/counting rules; edited gaps and selected outcomes prevent estimating a casino trigger distribution from this upload.

## Major award colors and reveal

The Confucius Say recording by Slot Trippers shows a [hollow flaming title and empty amount field](https://www.youtube.com/watch?v=l874jFsUyV8&t=360s), then [green cash](https://www.youtube.com/watch?v=l874jFsUyV8&t=370s), and finally the [green-filled MAJOR title with coins](https://www.youtube.com/watch?v=l874jFsUyV8&t=375s). The Major presentation follows these stages using its existing fitted phase clock. This does not change the committed award or the game’s probabilities.

The following [cash collection starts with an empty field until the first pickup lands](https://www.youtube.com/watch?v=l874jFsUyV8&t=378s). Cash pickups then show their own subtotal; the [combined win appears with the restored Confucius header](https://www.youtube.com/watch?v=l874jFsUyV8&t=405s). The display follows that separation while retaining the existing pickup and return timing. The lower WIN now keeps the named award while those symbols collect, then adds only their cash during the return. [The direct Confucius return](https://www.youtube.com/watch?v=l874jFsUyV8&t=400s) shows the lower WIN already above the completed $25 cash subtotal before reaching $597.04. The exact commit boundary and count curve remain small-screen timing adaptations, rather than recovered factory clocks.

The existing Major lettering, currency glyphs and registered fire excerpt were reconstructed from [General Tso footage](https://www.youtube.com/watch?v=XnCGvWkNlRg). That is family corroboration, rather than a recovered Confucius graphics ROM. The filled lettering is stored losslessly alongside the original cached material. Separate full-screen Mini/Minor celebrations are not inferred from their reel badges.

## Grand title and amount

Grand awards without a Major now use the collected introduction, hollow GRAND, red title and locked Grand amount, followed by the separate WINNER cash stage. [General Tso footage](https://www.youtube.com/watch?v=hY9mshB9Ubg&t=1144s) supplies a complete unobscured hollow contour; later views show reveal fire and red material. The native asset combines those measured contours with red face samples from [Queen Chiu footage](https://www.youtube.com/watch?v=rKEzUQXTY54&t=120s), an authored matte and a warm rim adaptation. It is a source-based family reconstruction, not recovered vendor alpha or a complete direct Confucius Grand reference.

The lower WIN counts prior winnings plus the locked Grand during the existing coin interval. The later cash pickup and return retain their separate subtotal. The source supports that order; phase mapping and the count curve remain local timing adaptations. Grand/Major combinations keep the combined WINNER display because their original award order is unverified; a combined amount is never labeled as the Grand alone. The Major-only cached full-screen fire shortcut is excluded from every Grand route so cached and direct composition agree.

The cache stores both Grand color planes with one identical alpha plane. Lossless recompression preserves all 730,224 earlier decoded bytes and offsets; earlier cached sprite data stays byte-identical.


## Free-game retrigger

A [recorded Confucius Say retrigger](https://www.youtube.com/watch?v=mQZbc-_wjO4&t=235s) shows game 2 of 6 with three Wisdoms, announces three extra games, counts the total through 7, 8 and 9, then starts game 3 of 9. The compact display preserves that order in one caption. Its 200 ms ticks are a local timing adaptation; sparse source samples do not establish a factory tick duration. This does not generalize to Québec program 1.01-69279, whose rules award six extra games.
