-- Bank B: the shop's bank. All amounts are whole paise, never decimals.

CREATE TABLE account (
    id      text PRIMARY KEY,
    name    text    NOT NULL,
    opening bigint  NOT NULL DEFAULT 0,
    balance bigint  NOT NULL CHECK (balance >= 0),
    is_open boolean NOT NULL DEFAULT true
);

-- One row for every payment ID ever received, refusals included.
-- A refusal has to be remembered: a late copy must not pay a shop whose customer was refunded.
CREATE TABLE incoming (
    payment_id text PRIMARY KEY,
    to_account text   NOT NULL,
    amount     bigint NOT NULL CHECK (amount > 0),
    decision   text   NOT NULL CHECK (decision IN ('CREDITED', 'REFUSED')),
    reason     text   NOT NULL DEFAULT '',
    decided_at timestamptz NOT NULL DEFAULT clock_timestamp()
);

CREATE TABLE ledger (
    payment_id text   NOT NULL REFERENCES incoming (payment_id),
    account    text   NOT NULL,
    amount     bigint NOT NULL,
    PRIMARY KEY (payment_id, account)
);
CREATE INDEX ledger_account ON ledger (account);
