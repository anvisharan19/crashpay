// Every choice the dashboard offers, in the order a payment meets them.
export const faults = [
  { id: 'none', label: 'nothing goes wrong' },
  { id: 'A_AFTER_HOLD', crash: 'A_AFTER_HOLD', label: 'Bank A dies right after taking the money' },
  { id: 'B_BEFORE_COMMIT', crash: 'B_BEFORE_COMMIT', label: 'Bank B dies just before saving the payment' },
  { id: 'B_AFTER_COMMIT', crash: 'B_AFTER_COMMIT', label: 'Bank B pays the shop, then dies before replying' },
  { id: 'LOSE_REPLY', network: 'LOSE_REPLY', label: 'Bank B pays the shop, but its reply gets lost' },
  { id: 'A_AFTER_REPLY', crash: 'A_AFTER_REPLY', label: 'Bank A dies before writing down the reply' },
  { id: 'SEND_TWICE', network: 'SEND_TWICE', label: 'the network delivers the message twice' },
  { id: 'LATE_COPY', network: 'LATE_COPY', label: 'a second copy of the message arrives late' },
]

const problems = {
  MONEY_LOST: 'Asha paid, but the shop did not get all of the money',
  MONEY_CREATED: 'The shop received money that nobody paid',
  CHARGED_TWICE: 'Asha was charged twice',
  SHOP_PAID_TWICE: 'The shop was paid twice',
  STUCK: 'The payment is stuck',
  WRONG_ANSWER: 'Asha was told the wrong result',
}
export const explain = (kinds) => kinds.map((k) => problems[k] ?? k)
