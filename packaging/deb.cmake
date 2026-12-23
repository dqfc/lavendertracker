# Makes the package for Ubuntu, Debian and their relatives:
#   cd build && cpack -G DEB
# It uses the Qt of the system, so it is small, and apt installs what is missing.
# Build it on the oldest system it should run on.

# Only the package needs these files, so "cmake --install" leaves them out.
set(doc_dir ${CMAKE_INSTALL_DATADIR}/doc/lavendertracker)
install(FILES packaging/copyright DESTINATION ${doc_dir} COMPONENT deb EXCLUDE_FROM_ALL)
install(FILES resources/sounds/CREDITS.md DESTINATION ${doc_dir} RENAME sounds.md COMPONENT deb EXCLUDE_FROM_ALL)
install(FILES resources/songs/CREDITS.md DESTINATION ${doc_dir} RENAME songs.md COMPONENT deb EXCLUDE_FROM_ALL)
set(CPACK_INSTALL_CMAKE_PROJECTS
  "${CMAKE_BINARY_DIR};${PROJECT_NAME};ALL;/"
  "${CMAKE_BINARY_DIR};${PROJECT_NAME};deb;/")

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME lavendertracker)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
# Without this, the folders in the package get the permissions of whoever builds it.
set(CPACK_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
  OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "dqfc <dqfc@users.noreply.github.com>")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/dqfc/lavendertracker")
set(CPACK_DEBIAN_PACKAGE_SECTION sound)
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION "music tracker that explains itself
Lavender Tracker is a music tracker in the style of Impulse Tracker, Schism
Tracker and OpenMPT, made for people who have never used one. You write music
by filling in a grid, one note at a time.
.
It comes with a guided tour, a manual, a library of ready-made sounds and a
demo song. It opens .it, .xm, .s3m and .mod files and exports WAV.")

# The libraries it is linked to are found by dpkg-shlibdeps. These two are only looked for
# while it runs: one plays the sound, the other loads MP3, FLAC and OGG files.
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "libpulse0, ffmpeg")

include(CPack)
