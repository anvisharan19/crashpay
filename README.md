# CrashPay

[![CI](https://github.com/anvisharan19/crashpay/actions/workflows/ci.yml/badge.svg)](https://github.com/anvisharan19/crashpay/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**Payments between two banks that stay correct when a server is killed halfway, and a lab that kills them to prove it.**

Asha pays a shop ₹500. Her money is in Bank A and the shop's account is in Bank B. If a server dies between taking the
money and adding it, the ₹500 can vanish, or the shop can be paid twice when Asha presses Pay again. The banks have
separate databases, so one database transaction can't cover both steps.

CrashPay is for backend developers who want to see how this is solved, and what happens when it isn't.

![The same crash on both versions: CrashPay pays the shop once, the simple version pays it twice](docs/demo.gif)

## Results

Both versions played the same 1,000 scenarios. The simple version is a common first attempt: take the money, call the
other bank, refund on an error.

| What went wrong | CrashPay failed | Simple version failed |
|---|---|---|
| Bank A killed at a chosen point | 0 of 341 | 263 of 341 |
| Bank B killed at a chosen point | 0 of 181 | 56 of 181 |
| Killed at a random moment | 0 of 270 | 124 of 270 |
| Only a network fault | 0 of 208 | 129 of 208 |
| **Total** | **0 of 1,000** | **572 of 1,000** |

A scenario fails if any customer or shop ends with the wrong amount, or a payment is stuck. A bank was really killed in
785 of CrashPay's scenarios. The simple version lost money in 227 scenarios and paid a shop twice in 306.

| Other checks | Result |
|---|---|
| **Can the lab find bugs?** Four versions of CrashPay, each with one protection removed | All 4 caught, after 1, 5, 18 and 70 scenarios |
| **Load test:** 32 customers paying nonstop, three runs of 20 seconds | About 1,140 payments a second, none failed |
| **Response time** during the load test | 95% finished within about 38 ms |
| **Automated tests** | 49, using real PostgreSQL databases |

Measured on 26 December 2026 on one laptop (Ryzen 7 7435HS, 16 GB memory) with everything in Docker. All customers and
payments are simulated. The full counts are in [results/crash_campaign.json](results/crash_campaign.json).

## How it stays correct

1. **Every payment has an ID** that Asha's app picks before the first press. The same ID is never processed twice.
2. **The money goes on hold first,** so it always has a recorded place.
3. **The next job is saved together with the hold,** so a crash can't erase it.
4. **Recovery asks Bank B again** about every unfinished payment. If Bank B already paid, it repeats its answer.
5. **Only a clear refusal leads to a refund.** No answer means the money stays on hold. Bank B remembers refusals too,
   so a late copy of a message can't pay the shop after Asha got her money back.

```mermaid
flowchart LR
    U[Asha's app] -- payment ID --> A[Bank A]
    A --> DA[(PostgreSQL)]
    A -- same ID on every retry --> L{{Crash Lab<br>loses, repeats or delays messages}}
    L --> B[Bank B]
    B --> DB[(PostgreSQL)]
    L -. kills .-> A
    L -. kills .-> B
    L -. checks the balances .-> DA & DB
```

More in [docs/architecture.md](docs/architecture.md) and [docs/decisions.md](docs/decisions.md).

## Run it

You need [Docker](https://www.docker.com/).

```bash
git clone https://github.com/anvisharan19/crashpay.git
cd crashpay
docker compose up -d --build --wait
```

Open http://localhost:8100, choose what goes wrong and press **Pay ₹500**. To stop, run `docker compose down`, and add
`-v` to delete the stored data too.

## The Crash Lab

Each scenario comes from a number, so any run can be repeated. It picks from:

- a kill at one of 8 exact points in a payment, or at a random moment, in Bank A, Bank B or both
- a lost message, a lost reply, a message sent twice, or a copy that arrives late
- 1 to 6 customers paying at once, who press Pay up to 3 times, and a shop whose account may be closed

```bash
docker compose exec crash-lab crash-lab run --count 50
docker compose exec crash-lab crash-lab run --from 17 --count 1    # repeat scenario 17
```

The judge reads both databases itself. It knows nothing about how payments work and only looks at the money.

## Tests

```bash
docker compose run --rm --build tests    # 49 tests against real PostgreSQL databases
scripts/crash_campaign.sh                # 1,000 scenarios on 4 copies at once, needs Python
scripts/check_the_lab.sh                 # breaks CrashPay in 4 ways and expects the lab to notice
scripts/load_test.sh                     # needs k6
```

The scripts need Bash. On Windows, use Git Bash.

**Built with** C++17, PostgreSQL, Docker, React, GoogleTest, k6 and GitHub Actions.

## Limits

- This is a model with made-up money. It isn't connected to UPI or any real bank.
- The lab kills the bank programs but not PostgreSQL. It relies on PostgreSQL to keep what it has confirmed.
- No failures in these scenarios is strong evidence, not a mathematical proof.
- A scenario number always gives the same faults, but the exact timing between processes can differ.
- If Bank B never comes back, a payment stays pending. That is on purpose, because a refund could pay twice.
- There is no login. The ports are only open to your own computer and should stay that way.
- The simple version was written for this project, to show a common first attempt.

The ideas are well known: idempotency keys, the transactional outbox and double-entry ledgers.
[NovaPay](https://github.com/msaaaad/novapay) also combines them with crash recovery. This project's focus is the Crash Lab.

## Author

Ahana Sharan
