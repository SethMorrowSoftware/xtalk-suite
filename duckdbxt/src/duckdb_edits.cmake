# duckdb_edits.cmake - the edits duckdbxt makes to the pinned DuckDB before it
# is built. CMakeLists.txt includes this and calls ddx_edit_duckdb(<checkout>)
# at configure time, so a checkout given by hand
# (FETCHCONTENT_SOURCE_DIR_DUCKDB) gets them too.
#
# WHY. An Android app that opened a database could die there, now and then
# (OXT-Beyond's Android check, 2026-12-16 and 2026-12-24, 16 KB emulator:
# "Attempted to dereference unique_ptr that is NULL!", uncaught). Opening a
# database, DuckDB 1.5.6 looks for a memory limit in the app's cgroup file.
# Android lets an app see that memory.max is there and refuses its stat() and
# its open(). Three faults in a row turned that into an abort:
#
#   1. FileExists ignored stat()'s failure and read the mode out of a struct
#      nobody had filled in: whether the file "existed" depended on what the
#      stack held, which is why the crash came and went.
#   2. When it did, the refused open() threw, and a limit that cannot be read
#      became a database that cannot be opened.
#   3. The half-made DatabaseInstance was then destroyed, and its destructor
#      used a block allocator it did not have yet. That throws, in a
#      destructor, so no catch (the shim's guard() included) can stop it: the
#      process ends. Any refusal that early did it, on every platform; the
#      option block_allocator_memory=100000TB is one, on the 64-bit ones.
#
# DuckDB 2.0 has 1 and 3 in its own source and reads the cgroup files in a way
# that cannot throw. A pin bump to it should delete these edits.
#
# Each edit names the exact text it replaces and how often it stands there,
# and FAILS if that is not so, so a pin bump that moved it stops here. A file
# already edited is left alone. Plain CMake, so no platform needs patch.

function(ddx_edit file times old new why)
    file(READ "${file}" text)
    foreach(which old new)
        set(rest "${text}")
        set(n_${which} 0)
        string(LENGTH "${${which}}" len)
        string(FIND "${rest}" "${${which}}" at)
        while(at GREATER -1)
            math(EXPR n_${which} "${n_${which}} + 1")
            math(EXPR at "${at} + ${len}")
            string(SUBSTRING "${rest}" ${at} -1 rest)
            string(FIND "${rest}" "${${which}}" at)
        endwhile()
    endforeach()
    # Asked first: an edited text may hold the old one inside it.
    if(n_new EQUAL times)
        return()
    endif()
    if(NOT n_old EQUAL times OR NOT n_new EQUAL 0)
        message(FATAL_ERROR "duckdbxt: ${file} does not hold the text to replace ${times} time(s) (${why}); "
                            "re-read src/duckdb_edits.cmake against this DuckDB")
    endif()
    string(REPLACE "${old}" "${new}" text "${text}")
    file(WRITE "${file}" "${text}")
endfunction()

function(ddx_edit_duckdb source)
    # 1. A file whose stat() is refused is not a file DuckDB can use
    #    (FileExists and IsPipe, the POSIX ones).
    ddx_edit("${source}/src/common/local_file_system.cpp" 2
[=[			struct stat status;
			stat(normalized_file.c_str(), &status);
]=]
[=[			struct stat status;
			if (stat(normalized_file.c_str(), &status) != 0) {
				return false;
			}
]=]
        "the unchecked stat")

    # 2. A cgroup limit that cannot be read is no limit, for the memory and
    #    for the processors.
    ddx_edit("${source}/src/main/config.cpp" 1
[=[	return MaxValue<idx_t>(CGroups::GetCPULimit(fs, physical_cores), 1);
]=]
[=[	try {
		return MaxValue<idx_t>(CGroups::GetCPULimit(fs, physical_cores), 1);
	} catch (std::exception &) {
		return MaxValue<idx_t>(physical_cores, 1);
	}
]=]
        "the cgroup processor limit")
    ddx_edit("${source}/src/main/config.cpp" 1
[=[	auto cgroup_memory_limit = CGroups::GetMemoryLimit(fs);
]=]
[=[	optional_idx cgroup_memory_limit;
	try {
		cgroup_memory_limit = CGroups::GetMemoryLimit(fs);
	} catch (std::exception &) {
		cgroup_memory_limit = optional_idx();
	}
]=]
        "the cgroup memory limit")

    # 3. A database refused before it had a block allocator is destroyed
    #    without one.
    ddx_edit("${source}/src/main/database.cpp" 1
[=[	// flush allocations and disable the background thread
	config.block_allocator->FlushAll();
]=]
[=[	// flush allocations and disable the background thread
	if (config.block_allocator) {
		config.block_allocator->FlushAll();
	}
]=]
        "the destructor's block allocator")
endfunction()
