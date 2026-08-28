//   Pending.ino
//   the symbols ported code calls that later phases own.
//
//   AppRunner.ino is 4,049 lines and was taken across verbatim -- editing it to
//   remove calls into subsystems this board does not have yet would have meant
//   4,000 lines of divergence from DS for the sake of a handful of functions. This
//   file supplies those functions instead, so the port stays diffable and the
//   absent hardware is described in exactly one place.
//
//   Every entry names the file that replaces it. When that phase lands, its real
//   implementation arrives with the ported file and the entry here is deleted --
//   nothing else in the tree changes.
//
//   The rule these follow: fail in the direction that tells the truth. A .dapp
//   asking $wifi gets 0, not a fabricated address; WAVE reports failure rather than
//   silently playing nothing and letting a script think it worked.

//   ---- No battery/ADC divider known on V1.1 ----

//   Used by the status bar in DS and by the .dapp $battery builtin. -1 rather than 0
//   or 100: a script comparing against a threshold should see an obviously invalid
//   reading rather than a plausible-looking wrong one.
int readBatteryPercent() {
    return -1;
}

float readBatteryVoltage() {
    return -1.0f;
}
