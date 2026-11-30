# uchardet trimmed for ZhoConverterQt

A lightweight, locally maintained subset of uchardet 0.0.5 for interactive CJK legacy-encoding detection in
ZhoConverterQt.

The implementation retains the original Mozilla-derived coding state machines, character distribution models, and
Japanese context analysis, with additional validation and compatibility improvements.

## Supported Encodings

- **Big5** — Traditional Chinese.
- **GB18030** — Simplified Chinese, including the GB2312/GBK/GB18030 family.
- **Shift-JIS / CP932** — Japanese, including assigned Windows-31J extension pairs.

UTF-8, UTF-16, and UTF-32 detection are handled separately by the application's `EncodingDetector`.

Other language models, the universal detector, and the public `uchardet_*` C API are intentionally omitted.

## Local Improvements

This vendored implementation includes several fixes and enhancements beyond the original uchardet 0.0.5 implementation.

### GB18030 Validation

- Continue scanning after detecting a four-byte GB18030 signature instead of terminating at the first `eItsMe` state.
- Reset the coding state machine after each valid four-byte sequence.
- Validate four-byte pointers and reject out-of-range or unassigned pointer regions.
- Reject malformed byte sequences through explicit `eError` handling.
- Preserve four-byte sequence evidence separately from the original GB2312 character distribution score.
- Support four-byte sequences spanning consecutive input chunks.

These changes address limitations inherited from the original statistical detection implementation, particularly when
malformed bytes occur after a valid GB18030 signature.

### Shift-JIS / CP932 Compatibility

- Recognize assigned CP932 extension pairs.
- Validate extension pairs using a compact, static 384-byte lookup table.
- Reject invalid or unassigned extension pairs.
- Keep CP932 extension characters separate from the original Japanese character distribution model.
- Reset Japanese context across extension characters to avoid incorrect context scoring.

### Sample and Character Boundary Validation

- Explicitly reject candidates that encounter invalid coding states.
- Reject incomplete multibyte sequences at the actual end of the input.
- Distinguish a truncated detection sample from the actual end of the input.
- Preserve the original statistical confidence models and apply minimum-confidence and confidence-margin thresholds when
  selecting a candidate.

## Integration

The legacy-encoding fallback is exposed through:

```cpp
uchardet_trimmed::detectChineseLegacy()
```

Unicode detection is performed separately by `EncodingDetector` before invoking the legacy-encoding fallback.

For interactive file loading, legacy-encoding detection examines at most the first 128 KiB of input.

Batch conversion should remain strict UTF-8 and should not use this statistical detector.

## Detection Limitations

This implementation is a statistical encoding detector, not a complete file validator.

A structurally valid byte sequence does not necessarily identify its encoding uniquely. Ambiguous or insufficient
evidence may result in an `Unknown` result, allowing the user to select the encoding manually.

Malformed sequences outside the sampled region are not examined by the detector.

## Design Goals

- Lightweight CJK-focused encoding detection.
- Preserve the original statistical language models.
- Improve malformed-input handling without introducing external dependencies.
- Avoid unnecessary allocations and language models.
- Maintain predictable behavior across supported platforms.

## Regression Tests

Regression tests are maintained in `tests/batch_encoding_test.cpp` in the ZhoConverterQt repository, including GB18030
signature validation, malformed sequences, invalid pointers, and detection sample boundaries.

## Upstream and License

Based on [uchardet 0.0.5](https://github.com/BYVoid/uchardet/tree/v0.0.5), derived from Mozilla's universal charset
detection implementation.

The Mozilla-derived source files and frequency tables retain their original license headers. Upstream `COPYING` is
included.

Local modifications are maintained as part of ZhoConverterQt.