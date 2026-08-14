// Arduino requires a .ino named after the sketch folder, but deliberately keeps
// nothing in it: the .ino preprocessor reorders code and injects function
// prototypes, which does not play well with anonymous namespaces. All the
// actual firmware lives in main.cpp, compiled as plain C++.
//
// arduino-cli requires this file to exist and to be named after the folder —
// it is how a sketch is identified — so it cannot simply be renamed to .cpp.
//
// Build:
//   ./build-uf2.sh
// then double-tap RESET and drag build/firmware.uf2 onto the XIAO-SENSE volume.
