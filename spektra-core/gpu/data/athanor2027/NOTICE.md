# Third-party notices

## Sony ILCE-7M4 (A7 IV) spectral sensitivities
`data/camera/Sony_ILCE-7M4_380_780_5.json`. Created by Wētā Digital ("wetadigital", measured with their "lightsaber"
system, 2025-11-09) and distributed with PhysLight: https://github.com/wetadigital/physlight
Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
The file is included unmodified.

## Redistributed third-party data
- `data/public/athanor2027_public_extra.tsv`: 210 spectra from "Munsell soil color chart: a spectral reflectance
  dataset" (R. Z. Fadillah, doi:10.5281/zenodo.8346858, CC BY 4.0) and 102 pigment spectra from the dataset of "An
  Integrate method for Color Correction based on Color Constancy for Early Mural Images in Mogao Grottoes" (Z. Liu,
  doi:10.5281/zenodo.7013793, CC BY 4.0). Changed from the originals: brought to 380–780 nm at 5 nm.
- `figures/samples/portrait_*`, `docs/img/portrait_*`: renders of eight photographs from the Signature Edits free RAW
  library (https://www.signatureedits.com/free-raw-photos/), by its contributing photographers, under the Signature
  Edits Free Raw Files License; not covered by this repository's licences.

## Public spectral datasets (not included; fetched by script, by hand, or through colour-science)
ISSA skin archive (Lu, Wuerger et al. 2025, CC BY 4.0) and Morimoto natural reflectances (CC BY 4.0), by
`src/fetch_public_data.py`; NIST skin reflectance and the University of Eastern Finland spectral database, by hand;
ACES training spectra and CIE 224:2017 colour fidelity samples, through colour-science. See data/README.md.
