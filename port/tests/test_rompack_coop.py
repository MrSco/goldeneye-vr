"""Two real PC copies must join and play the same natively imported hack."""
# gevr_run_tests: only on windows (the playtest reads window titles)
# gevr_run_tests: hosts on the game's port
from test_romimport_pack import main

if __name__ == "__main__":
    main(play=True)
