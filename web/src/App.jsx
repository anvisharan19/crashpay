import { useEffect, useRef, useState } from 'react'
import { explain, faults } from './faults.js'

const NOTE = 50000
const rupees = (paise) => '₹' + (paise / 100).toLocaleString('en-IN')
const sleep = (ms) => new Promise((done) => setTimeout(done, ms))

async function call(path, body) {
  const res = await fetch(path, body && { method: 'POST', body: JSON.stringify(body) })
  const reply = await res.json()
  if (!res.ok) throw new Error(reply.error)
  return reply
}

function Notes({ paise, kind = '' }) {
  return Array.from({ length: Math.round(paise / NOTE) }, (_, i) => (
    <span key={i} className={`note ${kind}`}>₹500</span>
  ))
}

function Place({ name, owner, up = true, paise, children }) {
  return (
    <div className={up ? 'place' : 'place down'}>
      <div className="place-name">
        <strong>{owner}</strong>
        <span>{up ? name : `${name} is down`}</span>
      </div>
      <div className="notes">
        <Notes paise={paise} />
        {children}
      </div>
      <div className="amount">{rupees(paise)}</div>
    </div>
  )
}

const start = { customer_paise: 200000, holding_paise: 0, shop_paise: 0, bank_a_up: true, bank_b_up: true, opening_paise: 200000, log: [], problems: [] }

function Verdict({ demo, waiting }) {
  if (!demo) return <p className="verdict">{waiting ? 'Waiting for its turn' : ''}</p>
  if (!demo.done) {
    const unaware = demo.holding_paise > 0 && demo.shop_paise > 0
    const text = unaware
      ? 'Pending. The shop has been paid, but Bank A does not know yet, so it keeps the ₹500 on hold.'
      : demo.status === 'PENDING' ? 'Pending. The money is on hold.' : 'Paying'
    return <p className="verdict">{text}</p>
  }
  if (demo.problems.length) return <p className="verdict bad">{explain(demo.problems).join('. ')}.</p>
  const paid = demo.shop_paise > 0
  return <p className="verdict good">{paid ? 'Paid once, and every rupee is accounted for.' : 'Refunded, and every rupee is accounted for.'}</p>
}

function Lane({ title, about, demo, waiting, hasHolding }) {
  const d = demo ?? start
  const difference = d.customer_paise + d.holding_paise + d.shop_paise - d.opening_paise
  // While a payment is moving between the simple banks, a gap is normal. It only counts at the end.
  const missing = d.done || !hasHolding ? Math.max(0, -difference) : 0
  const first = d.log[0]?.at
  return (
    <section className="lane" aria-label={title}>
      <header>
        <h2>{title}</h2>
        <p>{about}</p>
        <Verdict demo={demo} waiting={waiting} />
      </header>
      <div className={hasHolding ? 'places' : 'places two'}>
        <Place owner="Asha" name="Bank A" up={d.bank_a_up} paise={d.customer_paise} />
        {hasHolding && <Place owner="In transit" name="Bank A, holding account" up={d.bank_a_up} paise={d.holding_paise} />}
        <Place owner="Shop" name="Bank B" up={d.bank_b_up} paise={d.shop_paise} />
      </div>
      {missing > 0 && (
        <div className="missing">
          <Notes paise={missing} kind="ghost" />
          <span>{rupees(missing)} is not recorded anywhere</span>
        </div>
      )}
      {d.done && difference > 0 && <div className="missing">{rupees(difference)} more than there was at the start</div>}
      <table>
        <caption>What happened</caption>
        <tbody>
          {d.log.map((e, i) => (
            <tr key={i} className={/Killed|error/.test(e.what) ? 'bad' : ''}>
              <td>{((e.at - first) / 1000).toFixed(2)} s</td>
              <td>{e.who}</td>
              <td>{e.what}</td>
            </tr>
          ))}
        </tbody>
      </table>
    </section>
  )
}

export default function App() {
  const [fault, setFault] = useState('B_AFTER_COMMIT')
  const [open, setOpen] = useState(true)
  const [demos, setDemos] = useState({})
  const [running, setRunning] = useState(false)
  const [books, setBooks] = useState(null)
  const [error, setError] = useState('')
  const alive = useRef(true)
  useEffect(() => {
    alive.current = true
    return () => { alive.current = false }
  }, [])

  async function play(version) {
    const { crash = 'none', network = 'none' } = faults.find((f) => f.id === fault)
    const { id } = await call('/api/demo', { version, crash, network, shop_open: open })
    for (;;) {
      const state = await call(`/api/demo/${id}`)
      if (!alive.current) return
      setDemos((all) => ({ ...all, [version]: state }))
      if (state.done) return
      await sleep(120)
    }
  }

  async function pay() {
    setRunning(true)
    setError('')
    setDemos({})
    setBooks(null)
    try {
      await play('crashpay')
      setBooks(await call('/api/audit'))
      await play('simple')
    } catch (e) {
      setError(`The Crash Lab did not answer: ${e.message}. Check that all containers are running, then pay again.`)
    }
    setRunning(false)
  }

  return (
    <main>
      <div className="setup">
        <h1>Asha pays the shop ₹500, but</h1>
        <select aria-label="What goes wrong" value={fault} onChange={(e) => setFault(e.target.value)} disabled={running}>
          {faults.map((f) => <option key={f.id} value={f.id}>{f.label}</option>)}
        </select>
        <div className="actions">
          <button onClick={pay} disabled={running}>{running ? 'Paying' : 'Pay ₹500'}</button>
          <label>
            <input type="checkbox" checked={!open} onChange={(e) => setOpen(!e.target.checked)} disabled={running} />
            The shop's account is closed
          </label>
        </div>
        {error && <p className="verdict bad" role="alert">{error}</p>}
      </div>
      <div className="lanes">
        <Lane title="CrashPay" about="Payment ID, holding account and a saved job" demo={demos.crashpay} hasHolding />
        <Lane title="Simple version" about="Take the money, call the other bank, refund on an error" demo={demos.simple} waiting={running} />
      </div>
      {books && (
        <p className="books">
          {books.passed
            ? `Both banks' books agree after ${books.payments.toLocaleString('en-IN')} CrashPay payments.`
            : 'The two banks\' books do not agree.'}
        </p>
      )}
      <footer>The banks are real processes and really get killed. The money and the people are made up.</footer>
    </main>
  )
}
