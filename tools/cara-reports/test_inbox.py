import base64
import io
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from PIL import Image
import inbox


class TestInbox(unittest.TestCase):
    def test_flow(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(inbox,'DB',Path(folder)/'test.db'):
            raw = io.BytesIO()
            Image.new('RGB',(80,60),'teal').save(raw,'JPEG')
            data = dict(game='Test',description='Test',diagnostics='x'*8192,nonce='a'*32,
                        reviewed=True,screenshot=base64.b64encode(raw.getvalue()).decode())
            for bad in [dict(reviewed=False),dict(screenshot='AAAA'),dict(game=' '),
                        dict(diagnostics='a'*8193),dict(extra=True)]:
                self.assertEqual(inbox.handle('/api/reports',dict(data,**bad),1)[0],400)
            code, result = inbox.handle('/api/reports',data.copy(),1)
            self.assertEqual(code,201)
            self.assertEqual(set(result),{'ticket'})
            self.assertEqual(inbox.handle('/api/reports',data.copy(),2),(200,result))
            with inbox.connect() as db:
                token = db.execute('SELECT token FROM reports').fetchone()[0]
            self.assertEqual(inbox.handle('/api/view',dict(token=result['ticket']),2)[0],404)
            code, details = inbox.handle('/api/view',dict(token=token),2)
            self.assertEqual(code,200)
            self.assertTrue(details['screenshot'])
            self.assertEqual(inbox.handle('/api/view',dict(token=token),1+inbox.TTL)[0],404)
            with patch('inbox.time.time',return_value=1+inbox.TTL):
                inbox.deliver()
            with inbox.connect() as db:
                self.assertEqual(db.execute('SELECT COUNT(*) FROM reports').fetchone()[0],0)


if __name__ == '__main__':
    unittest.main()
