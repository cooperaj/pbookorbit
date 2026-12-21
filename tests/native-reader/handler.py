"""Run the real shell handler in a temporary layout with fake reader and client."""
from pathlib import Path
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import time
import unittest

SOURCE = Path(__file__).resolve().parents[2] / 'src/epub-handler.sh'
ENABLED = 'epub:@EPUB_file:1:pbo-epub.app,other.app:ICON_EPUB'
POSITION = 'pbr:/webkit?##epubcfi(/6/4!/4/22/1:283)'


class Handler(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = root = Path(tmp.name)
        self.reader = root / 'reader'
        self.client = root / 'client'
        self.book = root / "Grüße ' & $(false).EPUB"
        self.book.touch()
        self.config = root / 'extensions.cfg'
        self.config.write_text(ENABLED)
        # Firmware BusyBox has its own timeout syntax. Check argv and
        # shorten the watchdog only in the host-side stand-in.
        busybox = root / 'busybox'
        busybox.write_text(f'#!{sys.executable}\n' + """
import os, signal, sys
assert sys.argv[1:6] == ['timeout', '-t', '18', '-s', 'KILL']
signal.alarm(1 if os.environ['MODE'] == 'hung' else 18)
os.execv(sys.argv[6], sys.argv[6:])
""")
        busybox.chmod(0o755)
        self.handler = root / 'handler'
        self.handler.write_text(SOURCE.read_text().replace('/ebrmain/bin/eink-reader.app', str(self.reader))
                                .replace('/mnt/ext1/applications/pbookorbit/pbookorbit', str(self.client))
                                .replace('/mnt/ext1/system/config/extensions.cfg', str(self.config))
                                .replace('/mnt/ext1/pbo-epub-start.log', str(root / 'start.log'))
                                .replace('/bin/busybox', str(busybox))
                                .replace('/tmp/pbo-epub-XXXXXX', str(root / 'pbo-epub-XXXXXX')))
        log = r'''#!/bin/sh
printf '%s\n' "$@" >"$0.log"
'''
        self.reader.write_text(log)
        self.client.write_text(r'''#!/bin/sh
if [ "$1" = --epub-choice ]; then
    printf '%s\n' "$@" >>"$0.dialog.log"
    [ "$MODE" != unseen ] || exit 1
    : >"$2/visible"
    case "$MODE" in
        hung) exec sleep 15 ;;
        nochoice) cp "$RESPONSE" "$2/result"; exit 0 ;;
        choosing) echo 2 >"$2/choice"; sleep 0.6 ;;
        delayed|missing) echo 1 >"$2/choice" ;;
        later) echo 3 >"$2/choice" ;;
    esac
    exit 0
fi
printf '%s\n' "$@" >"$0.log"
case "$MODE" in
    handover)
        (sleep 0.3; cp "$RESPONSE" "$3/temp" && mv "$3/temp" "$3/result") &
        exit 0 ;;
    timeout) sleep 6; exit 0 ;;
    symlink) ln -s "$RESPONSE" "$3/result"; exit 0 ;;
    choosing|nochoice|hung|unseen|delayed|missing|later)
        echo '13.11 14.40' >"$3/choosing"
        case "$MODE" in missing|unseen|hung|nochoice) exit 0 ;; esac
        while [ -d "$3" ] && [ ! -f "$3/choice" ]; do sleep 0.05; done
        if [ "$MODE" = delayed ]; then sleep 0.4; fi ;;
esac
cp "$RESPONSE" "$3/temp" && mv "$3/temp" "$3/result"
''')
        self.reader.chmod(0o755)
        self.client.chmod(0o755)

    def invoke(self, answer=b'local\n', mode='', extra=(), client=True, position=None):
        response = self.root / 'reply'
        response.write_bytes(answer)
        for log in self.root.glob('*.log'):
            log.unlink()
        env = dict(os.environ, MODE=mode, RESPONSE=str(response))
        start = time.monotonic()
        subprocess.run([os.environ.get('TEST_SHELL', 'sh'), self.handler, self.book, *extra],
                       check=True, timeout=9, env=env)
        elapsed = time.monotonic() - start
        args = [str(self.book)]
        if position:
            args += ['-force_read_position', position]
        self.assertEqual((self.root / 'reader.log').read_text().splitlines(), args + list(extra) + ['-blink'])
        status = (self.root / 'start.log').read_text().strip()
        self.assertRegex(status, r'^\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2} ')
        self.assertNotIn(str(self.root), status)
        self.assertNotIn(str(self.book), status)
        self.assertNotIn('epubcfi', status)
        log = self.root / 'client.log'
        self.assertEqual(log.exists(), client)
        if client:
            args = log.read_text().splitlines()
            self.assertEqual(args[:2], ['--epub-background', str(self.book)])
            mailbox = Path(args[2])
            self.assertEqual(mailbox.parent, self.root)
            self.assertRegex(mailbox.name, r'^pbo-epub-[A-Za-z0-9]{6}$')
            dialog = self.root / 'client.dialog.log'
            if mode in ('choosing', 'nochoice', 'hung', 'unseen', 'delayed', 'missing', 'later'):
                self.assertEqual(dialog.read_text().splitlines(), ['--epub-choice', str(mailbox)])
                label = {'unseen': 'dialog-unseen', 'hung': 'dialog-timeout'}.get(mode, 'dialog-ended')
                self.assertIn(label, status)
            else:
                self.assertFalse(dialog.exists())
            if position:
                if mode == 'choosing':
                    self.assertEqual((mailbox / 'choice').read_bytes(), b'2\n')
                    self.assertTrue((mailbox / 'visible').exists())
                self.assertEqual(stat.S_IMODE(mailbox.stat().st_mode), 0o700)
                self.assertEqual((mailbox / 'accepted').read_bytes(), b'')
                self.assertEqual((mailbox / 'result').read_bytes(), answer)
                shutil.rmtree(mailbox)
            else:
                self.assertFalse(mailbox.exists())
        return status.split()[-1], elapsed

    def test_local(self):
        status, elapsed = self.invoke(extra=('extra value', ''))
        self.assertEqual(status, 'local')
        self.assertLess(elapsed, 2)

    def test_server(self):
        for pos in (POSITION, 'pbr:/webkit?##epubcfi(/6/24!/4/102/2/1:0)'):
            self.assertEqual(self.invoke((pos + '\n').encode(), position=pos)[0], 'position')

    def test_handover(self):
        self.assertEqual(self.invoke((POSITION + '\n').encode(), mode='handover', position=POSITION)[0], 'position')

    def test_explicit_position(self):
        self.assertEqual(self.invoke(extra=('-force_read_position', POSITION), client=False)[0], 'explicit-position')

    def test_invalid(self):
        for answer in (b'', b'unknown\n', b'local\nlocal\n', POSITION.encode(),
                       (POSITION + '\nextra').encode(), (POSITION + '\n\n').encode(),
                       (POSITION + '\0\n').encode(), (POSITION.replace('/22/', '/23/') + '\n').encode(),
                       (POSITION.replace(':283', ':2$(false)') + '\n').encode(),
                       (POSITION.replace(':283', ':' + '1' * 600) + '\n').encode()):
            self.assertEqual(self.invoke(answer)[0], 'invalid-reply')
        self.assertEqual(self.invoke((POSITION + '\n').encode(), 'symlink')[0], 'invalid-reply')

    def test_wait(self):
        status, elapsed = self.invoke(mode='timeout')
        self.assertEqual(status, 'no-reply')
        self.assertTrue(4.9 <= elapsed < 8)

    def test_foreground_choice(self):
        status, elapsed = self.invoke((POSITION + '\n').encode(), mode='choosing', position=POSITION)
        self.assertEqual(status, 'position')
        self.assertTrue(0.6 <= elapsed < 3)
        self.assertEqual(self.invoke(mode='later')[0], 'local')
        status, elapsed = self.invoke(mode='delayed')
        self.assertEqual(status, 'local')
        self.assertTrue(0.4 <= elapsed < 3)

    def test_missing_choice(self):
        for mode in ('nochoice', 'hung', 'unseen'):
            status, elapsed = self.invoke((POSITION + '\n').encode(), mode=mode)
            self.assertEqual(status, 'no-choice')
            self.assertLess(elapsed, 3)

    def test_missing_result_after_dialog(self):
        status, elapsed = self.invoke(mode='missing')
        self.assertEqual(status, 'no-reply')
        self.assertTrue(4.9 <= elapsed < 8)

    def test_client_unavailable(self):
        self.client.unlink()
        self.assertEqual(self.invoke(client=False)[0], 'client-or-book-missing')

    def test_disabled(self):
        self.config.write_text('epub:@EPUB_file:1:other.app,pbo-epub.app:ICON_EPUB')
        self.assertEqual(self.invoke(client=False)[0], 'startup-off')
        self.config.unlink()
        self.assertEqual(self.invoke(client=False)[0], 'startup-off')

    def test_reject_unexpected_arguments(self):
        for args in ([], ['other.pdf'], ['-option.epub']):
            self.assertEqual(subprocess.run(['sh', self.handler, *args], timeout=3).returncode, 2)


if __name__ == '__main__':
    unittest.main()
