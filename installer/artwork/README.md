# Unlimited artwork

The local Photoshop master is `dist/press-v1.1.1/rockport.psd`. Open **Window → Layer Comps** to switch between the 22 views. The repository and Setup use exported images. The master stays local and is excluded from the installer.

| Page | Layer comp | Inno input | Layers | Masks |
| --- | --- | --- | ---: | ---: |
| Welcome | 18 · Bienvenida | [garage.png](garage.png) | 32 | 4 |
| Directory, options, review and progress | 19 · Taller y progreso | [workshop.png](workshop.png) | 23 | 3 |
| Result | 20 · Parrilla final | [grid.png](grid.png) | 21 | 2 |

The three slashes use the colours sampled from the M3 GTR grille, from left to right — cool white `#EAF1F0`, turquoise `#14A0C0` and orange-red `#E06335`. The welcome screen repeats them beside the Unlimited lettering. The progress meter and other amber details keep their own palette.

## Editing in Photoshop

Select the view, expand its group in **Layers** and double-click the visible smart object thumbnail. Edit and export the background inside that object at its native 1600 × 1000 resolution. Save the embedded contents, then save the master. The graphite margins on the 1600 × 684 review canvas are only for previewing different aspect ratios.

Each background has a Camera Raw smart filter. Double-click the filter to adjust exposure, highlights, shadows, white balance, saturation and individual colour ranges. The other layers contain the original crops, masked secondary exposures, the ink texture from the game menu, highlight diffusion, high-pass detail, film grain and live type. Fonts used in the artwork are Impact, Franklin Gothic Heavy Italic and Consolas Bold Italic.

Keep the left side readable. The body copy and interactive controls are drawn by Inno Setup for the selected language. The footer starts at 85.5% of the canvas height. Export as an sRGB PNG at the original dimensions and run the [interface checks](../../docs/compatibility-tests.md#installer-interface-checks) before repackaging. Rebuilding Setup only reads the PNGs and does not require Photoshop.

## Original capture inputs

The three installer backgrounds were prepared in Photoshop 2027 with Camera Raw 19.1 using the following captures. No generative imagery is included.

| Source | SHA-256 |
| --- | --- |
| `nfsmw000.tga` from the local Pictures folder | `2bf9e11c62fdd205a91ac3b7756758132c1ed4bce5a751a3342576dff05c381f` |
| `nfsmw001.tga` from the local Pictures folder | `d1e208e4433e436a8b2bbf321832aa2b5585f49e617142c6570acb55bc7d6d93` |
| [Race contact sheet](../../docs/images/xbox360-split-screen.jpg) | `8c3a4971005de42b1573882b671bbcae53847d5cb73faa966c04c51473520547` |

[compose.jsx](compose.jsx) records the original staging operations. For reconstruction only, work with temporary copies of the three inputs. Set `SOURCE` to that staging folder, `OUT` to an empty scratch directory and `PAGES` to `['garage','workshop','grid']` in Photoshop. The script writes intermediate documents and PNGs to `OUT` and proofs to `SOURCE`. Photoshop's noise filter can produce small differences between runs. For normal edits, use the saved master.

## Rockport photography and lettering

The [GitHub gallery](../../docs/images/v1.1.1/README.md) uses the sRGB JPEG exports and two installer previews in `docs/images/v1.1.1`. The source material is embedded in the same Photoshop document.

- **01 · Portada** and **21 · Unlimited Manager** are the 1600 × 684 covers for [1.1.1](../../docs/images/v1.1.1/rockport.jpg) and [1.1.2](../../docs/images/v1.1.2/rockport.jpg). Both use the same embedded 3840 × 5383 original, `need-for-speed-most-wanted-2005-key-art.jpg`. The M3, factory, clouds and pavement use separate masks. The wider 2048 × 1152 view carries the scene to both edges of the canvas. Both sources keep their original proportions. The Camera Raw grade, downtown exposure, overpass reflection and local colour adjustments can be edited separately. The HD `MW_LOGO` texture from `GLOBAL/GLOBALA.BUN` is preserved alongside its white ink treatment. The Unlimited signature has separate ink and wear layers. The edition and version remain live text.
- **02 · Versión 1.1.1** combines the traffic and escape frames. Open the embedded object and use **Window → Layer Comps** inside it to compare the original ink with **Cal y asfalto**, **Acero frío** and **Ocre de señal**. The release uses **Cal y asfalto**. For the [1.1.2 update](../../docs/images/v1.1.2/dispatch.jpg), select **22 · Actualización** and export the full master canvas to retain the Manager lettering.
- **03 · Garaje** preserves the earlier garage study with its individual layers.
- **04–10** hold the additional banners and composites. **11–17** hold the seven full-resolution frames. Inside each of the seven frames, switch between **01 · Fotografía** for the clean grade and **02 · Unlimited 1.1.1** for the release notes. Each caption has a separate group with editable type, outlines and wear. Open the embedded objects to export at their original dimensions.

### Source studies

The staging script reconstructs the initial studies, including the garage version of the masthead. The final covers and the 22 layer comps were assembled directly in Photoshop. Keep the master outside the staging folders.

Work with copies of the three inputs above, [the garage contact sheet](../../docs/images/xbox360-garages.jpg) and these seven 1920 × 1200 PNGs. Use the staged names in the second column. The source filenames share the prefix `speed_2026_12_30_06_59_`.

| Capture suffix | Staged name | Export name |
| --- | --- | --- |
| `07_113.png` | `drive-01.png` | downtown |
| `12_847.png` | `drive-02.png` | overpass |
| `14_147.png` | `drive-03.png` | airfield |
| `34_421.png` | `drive-04.png` | traffic |
| `36_155.png` | `drive-05.png` | flash |
| `38_154.png` | `drive-06.png` | coldfront |
| `42_355.png` | `drive-07.png` | escape |

Set `SOURCE` and `OUT` to separate staging and output directories. Set `PAGES` in this order. The flash composite uses the graded coldfront road, and later compositions read merged copies of the saved PSDs.

```js
var PAGES = [
    'downtown', 'overpass', 'airfield', 'traffic', 'coldfront', 'flash', 'escape',
    'rockport', 'dispatch', 'launch', 'cover', 'skyline', 'pursuit', 'local', 'garages', 'discx'
];
```

Run the script in Photoshop with Camera Raw installed. Check the result string and inspect the 850-pixel proofs in the staging directory. Compare the full-size exports before replacing the documentation images. The installer previews use captures from [the hidden wizard tests](../../docs/compatibility-tests.md#installer-interface-checks) with the updated grille colours.
