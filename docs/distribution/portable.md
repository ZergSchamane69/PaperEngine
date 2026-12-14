PaperEngine | Portable for Windows x64
======================================

Extract the entire archive and keep both executables and data files together.
Quit any other PaperEngine instance first. Open PaperEngine.Manager.exe,
choose a wallpaper under “Bibliothek” and preview it. “Aktivieren” starts
the desktop wallpaper. Use “Übernehmen” to apply edits and “Preset speichern”
to save a preset. Closing the manager leaves the wallpaper running. Choose
“PaperEngine beenden” from the tray or under “Allgemein” to quit.

Requirements and storage
------------------------

Use an interactive Windows 11 x64 Explorer session with at least one display
and a Direct3D 11 driver with BGRA support. The build uses SSE2, DXGI,
Direct2D and DirectWrite. The Visual C++ runtime is linked statically.
No installer or startup entry is needed. Temporary windows behind the icons
leave your Windows wallpaper setting intact. The default uses Windows display
coordinates and 30 FPS. Physical character sizes can vary with display density.

Presets, confirmed selection and thumbnails stay on this PC under
%LOCALAPPDATA%\PaperEngine.Portable, separate from the regular profile.
Logs go next to the executable or in the profile if the folder is read-only.
PaperEngine.exe opens the manager by default. Use --preview for a separate
preview, --desktop for a direct start and --stop to stop the runtime.

Cosmic Explorer
---------------

Zoom out or focus a galaxy in the destination list. “Zur Erde” returns to
Earth. Under “Zeit …”, use “Zeit setzen” for a paused date, “Jetzt” for UTC,
or choose a speed and “Vorwärts” or “Rückwärts”. Under “Satelliten …”, choose
a group and press “Bahndaten aktualisieren”. Try “Nur ISS”, “Echtzeit” and
“Verfolgen”. Downloads are cached under Cache\satellites in the profile.

Data credits
------------

Keep horizons-v1.bin beside both executables. PaperEngine samples and
interpolates geometric body centres from NASA/JPL Solar System Dynamics,
Horizons (2026-12-02), for 1972 through 2050. Missing, invalid or out-of-range
data use the Kepler approximation. Calendar conversions use ERFA 2.0.1.
https://ssd.jpl.nasa.gov/horizons/
See ERFA-LICENSE.txt, DirectXMath-LICENSE.txt and SGP4-NOTICE.txt.

Earth city lights from NASA Earth Observatory / Joshua Stevens, using
Suomi NPP VIIRS data from Miguel Román, NASA GSFC (Black Marble 2016).
https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps/
Maps from MESSENGER MDIS LOI (Applied Coherent Technology Corporation,
NASA, Johns Hopkins APL, Arizona State University, Carnegie Science,
USGS Astrogeology), NASA Ames Viking / USGS MDIM 2.1 (Mars) and NASA SVS /
Ernie Wright / Lunar Reconnaissance Orbiter (Moon). Orientation from
NASA JPL / NAIF pck00011.

This work has made use of data from the European Space Agency (ESA) mission Gaia, processed by the Gaia Data Processing and Analysis Consortium (DPAC). Funding for the DPAC has been provided by national institutions, in particular the institutions participating in the Gaia Multilateral Agreement.
PaperEngine derives directions and distances for Proxima Centauri and
Barnard's Star from two Gaia DR4 Nearest Stars Dynamics records (linear fit).
CC BY-NC 3.0 IGO. https://doi.org/10.17876/gaia/dr.4/133
https://gaia.aip.de/metadata/gaiadr4/nearest_stars_dynamics/
https://www.cosmos.esa.int/gaia
https://www.cosmos.esa.int/web/gaia/dpac/consortium
