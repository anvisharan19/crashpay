-- Bank A: the customer's bank. All amounts are whole paise, never decimals.

CREATE TABLE account (
    id      text PRIMARY KEY,
    name    text   NOT NULL,
    opening bigint NOT NULL DEFAULT 0,
    balance bigint NOT NULL CHECK (balance >= 0)
);

CREATE TABLE payment (
    id           text PRIMARY KEY,
    from_account text   NOT NULL REFERENCES account (id),
    to_account   text   NOT NULL,          -- an account at Bank B
    amount       bigint NOT NULL CHECK (amount > 0),
    status       text   NOT NULL CHECK (status IN ('PENDING', 'SUCCESS', 'REFUNDED', 'DECLINED')),
    reason       text   NOT NULL DEFAULT '',
    attempts     int    NOT NULL DEFAULT 0,
    created_at   timestamptz NOT NULL DEFAULT clock_timestamp(),
    finished_at  timestamptz
);
CREATE INDEX payment_newest ON payment (created_at DESC);

-- Every movement of money is two rows that add up to zero.
-- 'holding' and 'settlement' have no balance column: their balance is the sum of their rows,
-- so payments do not queue up behind one shared row.
CREATE TABLE ledger (
    payment_id text   NOT NULL REFERENCES payment (id),
    step       text   NOT NULL CHECK (step IN ('HOLD', 'SETTLE', 'REFUND')),
    account    text   NOT NULL,
    amount     bigint NOT NULL,
    PRIMARY KEY (payment_id, step, account)
);
CREATE INDEX ledger_account ON ledger (account);

-- The next thing to do for an unfinished payment. Saved in the same transaction as the hold.
CREATE TABLE job (
    payment_id  text PRIMARY KEY REFERENCES payment (id),
    next_try_at timestamptz NOT NULL
);
CREATE INDEX job_due ON job (next_try_at);

CREATE TABLE payment_event (
    id         bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
    payment_id text NOT NULL REFERENCES payment (id),
    at         timestamptz NOT NULL DEFAULT clock_timestamp(),
    what       text NOT NULL
);
CREATE INDEX payment_event_payment ON payment_event (payment_id, id);
