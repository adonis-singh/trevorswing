# LedgePath runtime tests (docs/re/ledgepaths.md). They replay the dev session dev/ledge-1s
# (tests/ledge/ledge_dev.spec, sliced with slice_rec.py); see README.md.
difftest(ledge_build build_test.cpp)
difftest(ledge_curve curve_test.cpp)
difftest(ledge_fill fill_test.cpp)
difftest(ledge_update update_test.cpp)
