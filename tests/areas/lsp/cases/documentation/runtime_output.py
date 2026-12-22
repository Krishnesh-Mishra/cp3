"""Documentation comments must preserve the program's runtime behavior."""

import subprocess

from support.client import write_fixture
from support.fixtures import DOCUMENTED, UNDOCUMENTED

def check_doc_comment_output(report, cp3c, work):
    """A doc comment never changes what a program does."""
    documented = write_fixture(work, "doc_documented.cp3", DOCUMENTED)
    undocumented = write_fixture(work, "doc_undocumented.cp3", UNDOCUMENTED)
    with_run = subprocess.run([cp3c, "run", documented], capture_output=True,
                              timeout=300)
    without_run = subprocess.run([cp3c, "run", undocumented], capture_output=True,
                                 timeout=300)
    with_out = with_run.stdout.replace(b"\r\n", b"\n")
    without_out = without_run.stdout.replace(b"\r\n", b"\n")
    report.check(
        "doc comment: the program's output is unchanged",
        with_out == without_out and with_run.returncode == without_run.returncode,
        "documented=%r undocumented=%r" % (with_out[:200], without_out[:200]),
    )
    report.check(
        "doc comment: the documented program still runs",
        with_run.returncode == 0 and b"3" in with_out and b"hello" in with_out,
        "%r / %r" % (with_out[:200], with_run.stderr[:200]),
    )
