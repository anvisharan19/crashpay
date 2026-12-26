// Steady load on Bank A: k6 run load/pay.js
// Every request is a new payment between a random customer and a random shop.
import { check } from 'k6'
import exec from 'k6/execution'
import http from 'k6/http'

const bankA = __ENV.BANK_A || 'http://localhost:8101'
const run = Date.now().toString(36)

export const options = {
  scenarios: { pay: { executor: 'constant-vus', vus: Number(__ENV.VUS || 32), duration: __ENV.DURATION || '20s' } },
  summaryTrendStats: ['med', 'p(95)', 'p(99)', 'max'],
  thresholds: { checks: ['rate==1'] },
}

export default function () {
  const n = (max) => 1 + Math.floor(Math.random() * max)
  const id = `load-${run}-${exec.scenario.iterationInTest}`
  const body = { from: `load-c${n(200)}`, to: `load-s${n(50)}`, amount_paise: 100 * n(500) }
  const res = http.put(`${bankA}/payments/${id}`, JSON.stringify(body), { tags: { name: 'pay' } })
  check(res, { 'payment succeeded': (r) => r.status === 200 && r.json('status') === 'SUCCESS' })
}
