# Rockport · Seven changes in 35 seconds

[Unlimited](../../../README.md) · [Standard Edition 1.1.1](../../releases/v1.1.1.md) · [Photoshop workflow](../../../installer/artwork/README.md)

[![The M3 in front of the downtown skyline](launch.jpg)](launch.jpg)

Follow a black Lancer from the downtown cranes to a police pursuit. Each stop pairs a solo gameplay capture with a change in 1.1.1. Select a frame to see the full 1920 × 1200 image. The notes are editorial overlays. [See the actual split-screen layouts](local.jpg) or [read the test results](../../verification-1.1.1.md).

## The run

[![Three views of the city, from the downtown crane to the airport approach](skyline.jpg)](skyline.jpg)

| [01 · Downtown](downtown.jpg) | [02 · Overpass](overpass.jpg) |
| --- | --- |
| [![A crane above the expressway](downtown.jpg)](downtown.jpg) | [![A flyover cuts across the road ahead](overpass.jpg)](overpass.jpg) |
| **06:59:07 · Startup resolution**<br>The whole skyline fits the 16:10 frame. The fix keeps a startup preset from shrinking the garage and menus into the corner of a larger screen. [Display tests](../../verification-1.1.1.md#display-size-at-startup-and-after-a-reset) | **06:59:12 · Minimap**<br>The map traces a loop under the flyover. When several players need the same map tile, split screen now handles that request once. [Performance checks](../../verification-1.1.1.md#other-graphics-and-performance-checks) |
| [**03 · Approach**](airfield.jpg) | [**04 · Traffic**](traffic.jpg) |
| [![Control tower on the horizon](airfield.jpg)](airfield.jpg) | [![Passing a loaded car transporter](traffic.jpg)](traffic.jpg) |
| **06:59:14 · Engine RPM**<br>The needle approaches 7,000 RPM. Each car gets its own scale. It can rise during a downshift, settle at idle and return to zero when the engine stops. [Instrument tests](../../verification-1.1.1.md#driving-and-instruments) | **06:59:34 · Shared keyboard**<br>Watch the transporter on the right. For quick corrections in split screen, the game gets the steering input on the first sample. Unlimited has removed its extra steering ramp. [Keys and bindings](../../player-guide.md#local-split-screen) |

## The pursuit

[![Approach, police flash and tachometer](pursuit.jpg)](pursuit.jpg)

| [05 · Flash](flash.jpg) | [06 · Cold front](coldfront.jpg) |
| --- | --- |
| [![Patrol lights reflected on the Lancer](flash.jpg)](flash.jpg) | [![The pursuit continues under blue storm clouds](coldfront.jpg)](coldfront.jpg) |
| **06:59:36 · HUD protection**<br>Setup checks the 295 HD interface files as a set. An incompatible file keeps the existing HUD in place. The flash blew out the road and sky in this frame. The Lancer and patrol car appear over the roadway and HUD from frame 06. | **06:59:38 · HUD layout**<br>The pursuit HUD lists two speeding infractions as the chevrons point right. In local races, the patch reuses unchanged layouts for each player. Police pursuits remain exclusive to solo play. |

[![The Lancer approaches twin towers in a shaft of sunlight](escape.jpg)](escape.jpg)

**[07 · Escape route](escape.jpg)** · **06:59:42** · The needle falls between the towers while the pursuit continues. The same [Standard installer](../../installation/README.md) handles a first install and an update in 12 languages. It skips identical runtime and controller libraries and reports any optional files it kept.

[![Standard Edition installer showing the progress meter](setup.png)](setup.png)

The 50-segment bar follows the transfer. Setup holds the last percentage point until its final checks pass. [See the Spanish preview](setup-es.png). Both previews show the updated M3 grille colours. The published installer retains the original gold stripes.

## The covers

[![Unlimited Standard Edition 1.1.1 release art](dispatch.jpg)](dispatch.jpg)

[![The Most Wanted M3 GTR set against the Rockport skyline](rockport.jpg)](rockport.jpg)

The cover aligns two views of the M3 GTR to extend the industrial skyline across the banner. Look for a second exposure from frame 01 and a reflection from frame 02 on the door. The Most Wanted lettering comes from the game’s HD `MW_LOGO` texture. The Unlimited signature was drawn for this edition. Each of the seven frames has its own colour and detail adjustments. See the [verification report](../../verification-1.1.1.md) for graphics tests.

[Garage cover](cover.jpg) · [Five garage views](garages.jpg) · [Local races](local.jpg) · [DISCX](discx.jpg) · [Setup in English](setup.png) · [Setup in Spanish](setup-es.png)
