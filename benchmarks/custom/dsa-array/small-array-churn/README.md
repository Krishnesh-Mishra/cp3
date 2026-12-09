# Small array churn

Three million calls each return a fresh three-element array. The caller reads
all three values and adds them to one checksum. Every implementation prints
`13500004500000`. Use each language's ordinary growable array where available.
The benchmark permits each compiler to inline the helper and eliminate
allocations it can prove safe.
