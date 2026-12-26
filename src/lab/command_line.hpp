#pragma once
#include <string>
#include <vector>

// crash-lab run [--from 1] [--count 50] [--version both|crashpay|simple] [--json] [--stop-on-failure]
// Asks the running lab to play the scenarios. Returns 1 if CrashPay failed any of them.
int run_from_command_line(const std::vector<std::string>& args);
