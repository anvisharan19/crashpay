# Decisions

**C++ for the banks.** Java with Spring Boot was the other choice and is more common in banking. C++ was chosen
because the author knows it better. It also restarts in milliseconds, which makes a run with real process kills
take about half a second.

**C++17, not C++20.** Ubuntu's libpqxx package is built as C++17, and linking it with C++20 code fails because the
library's symbols are different. Building libpqxx from source would have fixed it too, at the cost of slower builds.

**No distributed transaction.** Two-phase commit can cover two databases, but both banks would have to share a
coordinator, and a crash of that coordinator leaves rows locked in both. Here each bank only needs its own
transactions and a promise to give the same answer for the same ID.

**No message queue.** The job is a row in Bank A's own database, saved together with the hold. With a separate queue
such as Kafka, "save the hold" and "send the message" would again be two steps with a possible crash between them.

**A refusal is remembered.** Suppose Bank B refuses P-101 because the shop's account is closed, and the customer gets
the money back. If the account then reopens and a late copy of P-101 arrives, a forgotten refusal would pay the shop
as well. So refusals are stored exactly like credits.

**"We don't know" is never a refusal.** Only a clear "refused" leads to a refund. The price is that a payment stays
pending for as long as Bank B is unreachable.

**The holding account has no balance column.** Every payment touches it, so one row would make payments wait for each
other. Its balance is the sum of its ledger rows.

**The customer's app picks the payment ID,** before the first press. If the server picked it, a lost reply would
leave the customer without the ID needed for a safe retry.

**Network faults live outside the banks.** Bank A talks to Bank B through the Crash Lab, which can lose, repeat or
delay a message. The payment code contains named crash points but no pretend network errors.

**The lab is tested as well.** A lab that always says "0 failures" could simply be blind. `breakages/` holds four
patches that each remove one protection, and `scripts/check_the_lab.sh` expects the lab to fail all four.

## What went wrong

**Four builds at once froze Docker.** The first `check_the_lab.sh` built four copies of the C++ code in parallel, each
with one compiler for every CPU core. That used all the memory on a 16 GB laptop and Docker had to be restarted.
Builds now run one after another with four compile jobs, and at most two copies of the system run together.

**The lab failed its own run.** In scenario 132 of the first big campaign, a bank was told to die after 0 ms and was
gone before it could answer. The lab treated the silence as an error and stopped. The payment code was fine. Because
scenarios are numbered, the fix could be checked by replaying exactly that one. The campaign was then run again from
the start.

**Payments were slow to finish when many arrived at once.** In the second load test run, 4 of 22,733 payments came back
as "pending" after a second. The web library lets only 5 new connections wait, and Linux drops the rest and tries again
a second later. The drop counter matched the pending payments exactly. The line now holds 512. In the same test before
and after, payments that needed a second attempt went from 38 to 0. No money was wrong in either case, since recovery
finished them.
