# Architecture

## The parts

| Part | Job |
|---|---|
| **Bank A** (`src/bank_a`) | The customer's bank. Holds the money, asks Bank B, then finishes or refunds. Also runs recovery. |
| **Bank B** (`src/bank_b`) | The shop's bank. Decides once for each payment ID and repeats that answer forever. |
| **Crash Lab** (`src/lab`) | Kills the banks, disturbs the network between them and checks the money. Also serves the dashboard. |
| **Simple version** (`src/simple`) | The obvious first attempt, kept for comparison. |

Each bank has its own PostgreSQL. No transaction ever covers both.

## One payment

```mermaid
sequenceDiagram
    actor Asha
    participant A as Bank A
    participant B as Bank B
    Asha->>A: Pay ₹500, ID P-101
    Note over A: One transaction:<br/>₹500 to holding + job "ask Bank B"
    A->>B: P-101, ₹500 for the shop
    Note over B: One transaction:<br/>remember P-101 + pay the shop
    B-->>A: Credited
    Note over A: One transaction:<br/>empty holding + delete the job
    A-->>Asha: Success
```

If a process dies anywhere in this picture, the job is either still there or was never needed. Four recovery
workers look for jobs whose time has come and ask Bank B about the same ID again.

## The three possible answers

| Bank B's answer | What Bank A does |
|---|---|
| Credited | Moves the money from holding to settlement. The payment is a success. |
| Refused | Moves the money from holding back to the customer. |
| Anything else: timeout, dropped connection, error | Nothing. The money stays on hold and it asks again after 0.25 s, 0.5 s, 1 s, up to 5 s. |

## When is the money correct?

Adding up all accounts in both banks is not enough. After Bank B pays the shop and before Bank A hears about it,
that sum is ₹500 too high, and nothing is wrong. So each bank keeps a ledger in which every payment adds up to
zero, with a `settlement` account for what the banks owe each other. Once no payment is pending:

- the holding account is empty
- the two settlement accounts cancel out
- both banks list exactly the same successful payments
- every balance equals its opening amount plus its ledger rows

`GET /api/audit` on the Crash Lab checks all of these.

## How a run works

1. A seed picks the crash, the network fault, the number of customers (1 to 6), how often they press Pay again and whether the shop's account is open.
2. The lab opens a new customer and a new shop for each payment, directly in the databases.
3. It arms the fault and sends the payments at the same moment.
4. A bank reaches the chosen point and sends itself `SIGKILL`. A small shell script starts it again.
5. The lab waits until nothing is pending. A payment still pending after 20 seconds counts as stuck.
6. It opens all the shops and delivers any late copy.
7. It reads the balances from the databases and compares them. It does not trust what the banks say.

The same seed always gives the same scenario. The exact timing between processes can still differ.
