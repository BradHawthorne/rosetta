#!/usr/bin/env python3
"""CtrlReply verdict parsing against the fork's CURRENT reply formats.

Ledger LOOPA-09 (audit A37).  ctrl_session_check.py's GSQ-01 line was
`check(..., True)` and could not fail, and CtrlReply ignored the JSON envelope
on the premise that its `ok` inverted PASS (GSQ-01).  The fork fixed that
(a2ctrl-reply-v2: ok is true for OK, PASS and HALT), and also stopped passing
an unevaluable assert clause (GSQ-07: it now answers `status=FAIL
assert-unevaluated`).  CtrlReply read a `json ...` reply as status '' -- the
machine surface was simply unparsed.

The replies below are verbatim from GSSquared 0.11.1881+813914fe
(exe=11D522E1D6484289), captured 2026-10-22 over the CTRL rail.  CtrlReply now
takes the status from the envelope and requires the text's `status=` token and
the envelope's `ok` to agree with it; disagreement is INCONSISTENT, never ok.
No emulator is needed.
"""
from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emulator import CtrlReply, CtrlSession, CtrlStop  # noqa: E402

PASS_JSON = ('{"schema":"a2ctrl-reply-v2","ok":true,"status":"PASS","command":'
             '"assert peek:000300==$DE","text":"status=PASS assert pass=1 fail=0 '
             'path=probe_peek","data":null}')
FAIL_JSON = ('{"schema":"a2ctrl-reply-v2","ok":false,"status":"FAIL","command":'
             '"assert peek:000300==$99","text":"status=FAIL assert pass=0 fail=1 '
             'path=probe_peek FAIL peek:000300 == $99 (153) (actual=$DE (222))",'
             '"data":null}')
UNEVAL_TEXT = ("status=FAIL assert-unevaluated n=1 pass=0 fail=0 path=probe_peek "
               "'nosuchfield != $5 (5)' UNEVALUATED (see log)")


def envelope(**over) -> str:
    e = json.loads(PASS_JSON)
    e.update(over)
    return json.dumps(e)


class CtrlReplyTests(unittest.TestCase):
    def test_text_reply_unchanged(self):
        r = CtrlReply("cpu", "status=OK PC=00:1234", 1)
        self.assertEqual(r.status, "OK")
        self.assertTrue(r.ok)
        self.assertIsNone(r.envelope)

    def test_json_pass_is_pass(self):
        r = CtrlReply("json assert peek:000300==$DE", PASS_JSON, 2)
        self.assertEqual(r.status, "PASS")
        self.assertTrue(r.ok)
        self.assertIs(r.envelope["ok"], True)

    def test_json_fail_is_fail(self):
        r = CtrlReply("json assert peek:000300==$99", FAIL_JSON, 3)
        self.assertEqual(r.status, "FAIL")
        self.assertFalse(r.ok)

    def test_json_ok_false_with_text_pass_is_inconsistent(self):
        # LOOPX-01 negative control (c): the old GSQ-01 shape must not pass.
        r = CtrlReply("json assert x", envelope(ok=False), 4)
        self.assertEqual(r.status, "INCONSISTENT")
        self.assertFalse(r.ok)

    def test_json_status_disagreeing_with_text_is_inconsistent(self):
        r = CtrlReply("json assert x", envelope(status="FAIL", ok=False), 5)
        self.assertEqual(r.status, "INCONSISTENT")
        self.assertFalse(r.ok)

    def test_json_halt_is_not_ok_but_consistent(self):
        r = CtrlReply("json run-until 7E0000", envelope(
            status="HALT", ok=True, text="status=HALT halt=2 pc=$00:C071"), 6)
        self.assertEqual(r.status, "HALT")
        self.assertFalse(r.ok)      # callers branch on status for HALT/BUDGET

    def test_unparseable_json_is_not_ok(self):
        r = CtrlReply("json cpu", '{"schema":"a2ctrl-reply-v2","ok":tr', 7)
        self.assertFalse(r.ok)
        self.assertEqual(r.status, "INCONSISTENT")

    def test_unevaluated_assert_fails(self):
        # GSQ-07 resolved fork-side: an unknown field no longer passes `!=`.
        r = CtrlReply("assert nosuchfield!=5", UNEVAL_TEXT, 8)
        self.assertEqual(r.status, "FAIL")
        self.assertFalse(r.ok)
        self.assertTrue(r.unevaluated)


# LOOPX-02 item 1.  The fork's `protocol` reply (a2gspu_ctrl_cmds.cpp:1008-1010
# at cac3acdb) with A2GSPU_CTRL_ATOMIC set.  CtrlSession declares atomic writes
# and must refuse a rail that does not confirm the contract it relies on.
PROTOCOL_V2 = ("status=OK protocol version=2 transport=atomic-files sequence=strict "
               "ownership=session-json(enforced-by-client-script) replies=text "
               "json_wrapper='json <command>' schemas=a2systems-v1,a2suite-event-v1 "
               "poll=1ms-for-1s-after-ack,then-50ms cmd_guard=none(client-declares-atomic)")


class ProtocolHandshakeTests(unittest.TestCase):
    def check(self, text):
        return CtrlSession.protocol_problem(CtrlReply("protocol", text, 1))

    def test_v2_atomic_accepted(self):
        self.assertIsNone(self.check(PROTOCOL_V2))

    def test_version_1_refused(self):
        self.assertIn("version", self.check(PROTOCOL_V2.replace("version=2", "version=1")))

    def test_missing_version_refused(self):
        self.assertIn("version", self.check("status=OK"))

    def test_guard_still_on_refused(self):
        # The rail ignored A2GSPU_CTRL_ATOMIC: the declared contract is not in force.
        self.assertIn("cmd_guard", self.check(
            PROTOCOL_V2.replace("none(client-declares-atomic)", "20ms-reread")))

    def test_other_transport_refused(self):
        self.assertIn("transport", self.check(
            PROTOCOL_V2.replace("atomic-files", "socket")))

    def test_failed_reply_refused(self):
        self.assertIsNotNone(self.check("status=ERR unknown-cmd 'protocol'"))


# LOOPX-02 item 2.  `json run-until` answers an a2execution-v1 payload
# (a2gspu_ctrl_cmds.cpp:1738-1855 at cac3acdb).  run_until() returns only when
# the payload says the target was reached; every other stop is a typed CtrlStop.
def execution_reply(text_status, stop_reason, reached, *, cycles="120", insns="40",
                    schema="a2execution-v1", ok=None):
    data = {"schema": schema, "cycle_model": "in-command", "cycles": cycles,
            "instructions": insns, "target": 0x1234, "attempt_budget": 1000,
            "attempts": 40, "target_reached": reached, "completed": reached,
            "stop_reason": stop_reason, "cpu_after": {"pc": "00:1234"}}
    return json.dumps({"schema": "a2ctrl-reply-v2",
                       "ok": (text_status in ("OK", "PASS", "HALT")) if ok is None else ok,
                       "status": text_status, "command": "run-until 00:1234 1000",
                       "text": f"status={text_status} instr=40 cycles=120 (in-command)",
                       "data": data})


class RunUntilTests(unittest.TestCase):
    def session(self, text):
        s = CtrlSession.__new__(CtrlSession)
        s.sent = []

        def send(command, *, timeout=None):
            s.sent.append(command)
            return CtrlReply(command, text, len(s.sent))
        s.send = send
        return s

    def test_target_reached_returns_typed_counts(self):
        s = self.session(execution_reply("OK", "target_reached", True))
        r = CtrlSession.run_until(s, 0x001234, 1000)
        self.assertEqual(s.sent, ["json run-until 00:1234 1000"])
        self.assertEqual(r.execution["stop_reason"], "target_reached")
        self.assertEqual(r.cycles, 120)
        self.assertEqual(r.instructions, 40)

    def test_budget_exhausted_raises(self):
        s = self.session(execution_reply("BUDGET", "budget_exhausted", False))
        with self.assertRaises(CtrlStop) as cm:
            CtrlSession.run_until(s, 0x1234, 1000)
        self.assertEqual(cm.exception.stop_reason, "budget_exhausted")

    def test_breakpoint_parked_is_halted_not_budget(self):
        # Parked in front of a breakpoint the text says BUDGET; the payload says
        # halted, and the payload is the classification.
        s = self.session(execution_reply("BUDGET", "halted", False))
        with self.assertRaises(CtrlStop) as cm:
            CtrlSession.run_until(s, 0x1234, 1000)
        self.assertEqual(cm.exception.stop_reason, "halted")

    def test_reached_but_status_not_ok_is_refused(self):
        s = self.session(execution_reply("BUDGET", "target_reached", True))
        with self.assertRaises(CtrlStop) as cm:
            CtrlSession.run_until(s, 0x1234, 1000)
        self.assertEqual(cm.exception.stop_reason, "inconsistent")

    def test_reason_and_flag_disagree_is_refused(self):
        s = self.session(execution_reply("OK", "target_reached", False))
        with self.assertRaises(CtrlStop) as cm:
            CtrlSession.run_until(s, 0x1234, 1000)
        self.assertEqual(cm.exception.stop_reason, "inconsistent")

    def test_missing_payload_is_refused(self):
        s = self.session(envelope(status="OK", text="status=OK instr=40", data=None))
        with self.assertRaises(CtrlStop) as cm:
            CtrlSession.run_until(s, 0x1234, 1000)
        self.assertEqual(cm.exception.stop_reason, "no-execution-payload")

    def test_wrong_schema_is_refused(self):
        s = self.session(execution_reply("OK", "target_reached", True, schema="other"))
        with self.assertRaises(CtrlStop):
            CtrlSession.run_until(s, 0x1234, 1000)

    def test_bank_formatting(self):
        s = self.session(execution_reply("OK", "target_reached", True))
        CtrlSession.run_until(s, 0xFE0010, 5)
        self.assertEqual(s.sent, ["json run-until FE:0010 5"])


if __name__ == "__main__":
    unittest.main()
