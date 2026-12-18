# Licensing

No AstroSony project license has yet been selected. Do not assume permission to redistribute its source or binaries beyond the rights the owner grants.

The Sony Camera Remote SDK is supplied separately and is subject to Sony's terms. Do not commit its archives or restricted binaries, or redistribute them without confirming the applicable agreement. Its sample packages include third-party components and notices; inspect the precise package and preserve all required notices if those components are ever distributed.

Qt is available under commercial and open-source licensing options with conditions depending on modules, linkage and distribution. Choose and comply with the applicable terms before distribution.

## Debian INDI build

This build is for the licensed owner's local validation. Only source and packaging instructions go to Git. The [Sony SDK agreement](https://support.d-imaging.sony.co.jp/app/sdk/licenseagreement_d/en-US.html) permits conditional incorporation of library binaries. Before third-party distribution, review the applicable agreement for inseparable incorporation, warranty and prohibited-use disclosures and prior consent, support responsibilities, attribution and third-party terms. Preserve the bundled notices and check corresponding sources as described in [Debian setup](DEBIAN13.md). A local build does not establish redistribution clearance.

The driver dynamically links the target distribution's INDI driver library, LibRaw and CFITSIO. The INDI CCD source identifies GNU Library GPL v2, with package-wide LGPL and file-specific terms in the distribution's copyright file. LibRaw provides LGPL and CDDL options. CFITSIO has separate notices. No example driver code or copies of these system libraries are shipped in the package. Retain applicable notices, license texts, source access, library replacement and debugging rights when distributing. Review the exact installed package copyright files under `/usr/share/doc/` for libindi1 on Astroberry or libindidriver1 on stock Debian, libraw23t64 and libcfitsio10t64, alongside the Qt terms. Do not extend restrictions on Sony proprietary components to separately licensed libraries.
