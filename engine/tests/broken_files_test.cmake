# Files as the replica reads them, so this one needs src/ too, but no map: it makes its own small regions.
engine_test(broken_files_test PROJECT_DIR LINK engine_replica engine_measure_refusing
  PARTS fuzz one_bad_region taken_away changed_region colours exchanged refused_memory refused_mesh full_painter)
