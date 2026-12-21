# OMNISOURCE v1.1.9 — Gold Master & final approval

## Entry qualification

RC1 commit e688ef79d37cbf5bc19e6db28d7c13e765dfd5dc, Actions run 50773743480:
macOS ARM64 and Windows x64 both completed successfully. The two non-expired RC1
artifacts and their GitHub SHA-256 digests are recorded in the GM source lock.
Their digests refer to the Actions artifact containers, not the inner ZIP files.

Physical SSD and Logic Pro / Bitwig testing was confirmed by Didier for the
unchanged engine. Raw physical CSVs, exact test combinations and separate
Windows hardware evidence were not supplied; CI does not imply physical 36/36.

## Master freeze

The 33 source blobs are identical to the validated RC1. Plugin identity and
existing full regression gates are retained. The CMake/JUCE release version
is 1.1.9; GM1 is the master candidate. No DSP, format, or UI change.

Both GM1 build jobs must succeed (macOS AU/VST3/Standalone and Windows
VST3/Standalone). The final dependent approval job downloads both artifacts
from the same run, rechecks frozen sources, ZIP integrity, package layout,
macOS bundle version, Windows PE architecture, and recomputes manifests
including commit, run, individual archive SHA-256 and length. ARM64 machine
architecture is checked in the macOS build via lipo. It rejects mismatched
manifests and emits an independent CI approval JSON only after all checks pass.

An approval artifact is evidence of CI master approval, not of signing or
notarization. The commercial release remains separate via LIBERTY RELEASE
CENTER after successful master approval; no tag, publication or commercial
installer is created by this workflow.
