# Monocypher 4.0.3

These five files are unmodified copies of [the upstream release](https://monocypher.org/download/monocypher-4.0.3.tar.gz). See [LICENCE.md](LICENCE.md) for the upstream BSD-2-Clause and CC0-1.0 alternatives. Include the upstream notice when distributing under BSD-2-Clause.

The [published SHA-512](https://monocypher.org/download/monocypher-4.0.3.tar.gz.sha512) for the tarball is
`40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965`.

The OTA provider invokes the optional standard Ed25519 verifier. Its build uses
`-Irtcore/bi_trust_vendor/src`, function and data sections and linker garbage collection.
The firmware build must never link a development public key into the default or release profile.
