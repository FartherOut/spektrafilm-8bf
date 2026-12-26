# Credits and sources

Athanor by **Paulo Cunha Martins - Alchemy Color**. Every source material used, with its author, link, licence, and
whether this repository **redistributes** it or only **references** or **fetches** it.

## Software and methods

| Source | Author | Link | Licence | Here |
|---|---|---|---|---|
| spektrafilm (the simulation this table plugs into; profiles, film model, reflectance LUT format) | Andrea Volpato | https://github.com/andreavolpato/spektrafilm | code GPL-3.0; profiles / LUTs CC BY-SA 4.0 | referenced; `src/chain/` uses it as a library |
| Arctic 2026 (beta 04) reflectance table (format adopted, compared in benchmarks) | Andrea Volpato | spektrafilm `experimental` branch | CC BY-SA 4.0 | compared only; no Arctic data in Athanor's table |
| Hanatos spectral upsampling; Hanatos 2026 table (built with vkdt's 2026 tool; compared) | Johannes Hanika ("hanatos") | https://github.com/hanatos/vkdt | see vkdt's licence | compared only; not redistributed |
| colour-science (colorimetry, CMFs, illuminants) | Colour Developers | https://www.colour-science.org | BSD-3-Clause | dependency |
| PhysLight camera spectral sensitivities (Sony A7 IV) | Wētā Digital / Wētā FX | https://github.com/wetadigital/physlight | Apache-2.0 | **redistributed** unmodified: `data/camera/` (NOTICE.md) |
| Sigmoid-polynomial spectral model (rim of beta 2; own implementation from the paper) | Wenzel Jakob, Johannes Hanika, CGF 2019 | https://doi.org/10.1111/cgf.13613 | paper | method only |
| Wavelength-sweep check and the report that led to beta 2.1 (rim discontinuities) | Johannes Hanika (Hanatos) | report to the author | idea | method only |
| MST++ (spectral reconstruction from RGB; reviewed, not used) | Cai et al., CVPRW 2022 | https://github.com/caiyuanhao1998/MST-plus-plus | MIT | reference only |
| Open Film Tools, camera characterization (reviewed, not used) | Andreas Karge, HdM Stuttgart | https://www.hdm-stuttgart.de (Open Film Tools) | presentation | reference only |

## Data in or behind this repository

| Source | Author | Link | Licence | Here |
|---|---|---|---|---|
| HR-1 (Superchroma) and ColorChecker SG chart readings, i1Pro 3, M0 | Paulo Cunha Martins | this repository | CC BY-SA 4.0 | **redistributed**: `data/charts/` |
| CMP DT2, custom chart, ColorChecker Passport and Video readings (443 spectra; in training from Athanor 2027) | Paulo Cunha Martins | this repository | CC BY-SA 4.0 | **redistributed**: `data/charts/athanor2027_own_charts.tsv` |
| Munsell soil color chart: a spectral reflectance dataset (210; in training from Athanor 2027) | Riestiya Zain Fadillah | https://doi.org/10.5281/zenodo.8346858 | CC BY 4.0 | **redistributed**, brought to 380–780 nm at 5 nm: `data/public/athanor2027_public_extra.tsv` |
| Mogao Grottoes mural pigment spectra, dataset of "An Integrate method for Color Correction based on Color Constancy for Early Mural Images in Mogao Grottoes" (102; in training from Athanor 2027) | Zhen Liu | https://doi.org/10.5281/zenodo.7013793 | CC BY 4.0 | **redistributed**, brought to 380–780 nm at 5 nm: `data/public/athanor2027_public_extra.tsv` |
| Film exposure functionals for Athanor 2027's film term (24 representative films × 3 layers × 2 lights), derived from spektrafilm profiles and the author's datasheet builds | Paulo Cunha Martins; profiles by Andrea Volpato and the author | this repository | CC BY-SA 4.0 | **redistributed**: `data/athanor2027/film_functionals.npz` |
| Camera frames used for the image samples (S-Log3 video frames and raw stills) | Paulo Cunha Martins | this repository | CC BY-SA 4.0 | **redistributed** as downsized renders: `figures/samples/`, `docs/img/` |
| Portrait samples (8 raw stills, rendered and downsized) | Signature Edits and its contributing photographers | https://www.signatureedits.com/free-raw-photos/ | Signature Edits Free Raw Files License (not CC BY-SA; its terms exclude rights in recognizable people) | **redistributed** as downsized renders in `figures/samples/portrait_*` and `docs/img/portrait_*` |
| Kodak UltraMax 400 datasheet build (spektrafilm profile) | Paulo Cunha Martins, from Kodak's published datasheet; spektrafilm profile template by Andrea Volpato | this repository | CC BY-SA 4.0 | **redistributed**: `data/media/` |
| Yujiled LED and GE tungsten bulb spectra and their TM-30 reports | Paulo Cunha Martins | this repository | CC BY-SA 4.0 | **redistributed**: `data/illuminants/`, `figures/light_sources_tm30.png` |
| Film chart shots (patch values from scanned negatives; no images) | Paulo Cunha Martins | this repository | CC BY-SA 4.0 | **redistributed**: `data/film_patches/` |
| International Skin Spectra Archive (ISSA), 2,000 of 15,256 skin spectra | Lu, Wuerger et al., Sci. Data 12 (2025), doi:10.1038/s41597-025-04857-5 | https://doi.org/10.6084/m9.figshare.28228571.v4 | CC BY 4.0 | fetched (`src/fetch_public_data.py`) |
| NIST Reference Data Set of Human Skin Reflectance (100) | NIST (Cooksey et al.) | https://catalog.data.gov/dataset/reference-data-set-of-human-skin-reflectance | NIST data, public access | fetched (link) |
| Spectral dataset of natural objects measured in Japan, v1.2 (359) | Morimoto, Zhang, Fukuda, Uchikawa, Opt. Express, doi:10.1364/OE.441063 | https://doi.org/10.5281/zenodo.5217752 | CC BY 4.0 | fetched |
| RAW to ACES training spectra (190) | Academy of Motion Picture Arts and Sciences | https://github.com/AcademySoftwareFoundation/rawtoaces (via colour-science) | A.M.P.A.S. licence (permissive) | via colour-science |
| CIE 2017 colour fidelity index samples (99) | CIE 224:2017 | via colour-science | BSD-3 (colour-science distribution) | via colour-science |
| X-Rite ColorChecker | X-Rite / Calibrite | trademark of its owner | | the chart was measured by the author; no X-Rite reference data used |
| ColorChecker reference spectra (BabelColor average; only in the earlier table that fills cells where the solver fails, mostly outside the visible gamut; 2026 betas only, not in Athanor 2027) | Danny Pascale, BabelColor | via colour-science | BSD-3 (colour-science distribution) | via colour-science |

## Data NOT used in the published table

| Source | Author | Why it's out of Athanor |
|---|---|---|
| UEF Munsell matt (1,269) and natural colour spectra (219) | Computational Spectral Imaging Research Group, University of Eastern Finland, https://sites.uef.fi/spectral/databases-software/ | UEF states it grants no licence for commercial use. That's incompatible with CC BY-SA, which allows commercial use. Used only as an independent **test** set in `src/bench_final.py` (fetched by the user, not redistributed). |
| IT8.7 readings (the author's) | Paulo Cunha Martins | left out of training: photographic dyes; raised the cross-validated SG error. (CMP DT2, Passport and Video were out of the 2026 betas and are in Athanor 2027.) |
| FOGRA51 characterisation data | Fogra | tested for Athanor 2027, made no difference, not used |
| Raw chart photographs (ARW) | Paulo Cunha Martins | not shared (size, privacy); patch values are shared instead |
| USGS spectral library splib07, https://doi.org/10.5066/F7RR1WDJ (public domain) | U.S. Geological Survey | not used: its download hosts block automated fetching; infrared tails come from the training sets instead |
| ECOSTRESS spectral library, https://speclib.jpl.nasa.gov | NASA JPL / Caltech | not used: all rights reserved |

## Inspiration and thanks
Andrea Volpato, for spektrafilm and for releasing it under terms that keep film emulation free, credited and open.
