---
title: "string-switch"
description: "Dispatch two million input strings through sixteen literal cases and one default case. The input rotates through seventeen keys, including a miss with the same byte length as a..."
---
Dispatch two million input strings through sixteen literal cases and one default case. The input rotates through seventeen keys, including a miss with the same byte length as a matching key. Sum the selected case values and print `17999992`.

The workload measures literal dispatch with distinct case lengths. Use the language's string switch or match where available. The C++ entry dispatches on byte length and checks string equality within the selected case.

## Results

No recorded result for this case is present in `benchmarks/results.md`.
