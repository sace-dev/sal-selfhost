impl<'a, S: Read> Inbound<'a, S> {
    /// A reader with an empty buffer.
    pub fn new(src: &'a mut S) -> Self {
        Self { src, buf: Vec::new(), pos: 0 }
    }

    /// The buffered, unconsumed bytes.
    fn pending(&self) -> &[u8] {
        self.buf.get(self.pos..).unwrap_or_default()
    }

    // @sace-calls wire_io_status
    /// Reads more bytes; `false` at end of stream.
    fn fill(&mut self) -> Result<bool, i32> {
        if self.pos == self.buf.len() {
            self.buf.clear();
            self.pos = 0;
        }
        let start = self.buf.len();
        self.buf.resize(start + WIRE_CHUNK, 0);
        loop {
            let got = self.buf.get_mut(start..).map_or(Ok(0), |room| self.src.read(room));
            match got {
                Ok(n) => {
                    self.buf.truncate(start + n);
                    return Ok(n > 0);
                }
                Err(err) if err.kind() == ErrorKind::Interrupted => {}
                Err(err) => {
                    self.buf.truncate(start);
                    return Err(wire_io_status(&err));
                }
            }
        }
    }

    // @sace-calls pending
    // @sace-calls fill
    /// The next message head through its blank line; `None` on a clean end of stream before
    /// any byte of it.
    ///
    /// # Errors
    /// `ERR_HTTP_PROTOCOL` past [`MAX_HEAD_BYTES`], on a truncated head, or at once when the
    /// first byte cannot start an HTTP/1.1 head (a TLS `ClientHello` sent to a plain port);
    /// read failures.
    pub fn read_head(&mut self) -> Result<Option<Vec<u8>>, i32> {
        loop {
            let pending = self.pending();
            if let Some(end) = pending.windows(4).position(|w| w == b"\r\n\r\n") {
                let head = pending.get(..end + 4).unwrap_or_default().to_vec();
                self.pos += end + 4;
                return Ok(Some(head));
            }
            let alien = pending.first().is_some_and(|b| !b.is_ascii_alphabetic() && *b != b'\r' && *b != b'\n');
            if alien || pending.len() > MAX_HEAD_BYTES {
                return Err(handles::ERR_HTTP_PROTOCOL);
            }
            if !self.fill()? {
                return if self.pending().is_empty() { Ok(None) } else { Err(handles::ERR_HTTP_PROTOCOL) };
            }
        }
    }

    // @sace-calls pending
    // @sace-calls fill
    /// One CRLF- (or LF-) terminated line without its terminator, at most `limit` bytes.
    fn read_line(&mut self, limit: usize) -> Result<Vec<u8>, i32> {
        loop {
            let pending = self.pending();
            if let Some(i) = pending.iter().position(|b| *b == b'\n') {
                let mut line = pending.get(..i).unwrap_or_default().to_vec();
                self.pos += i + 1;
                if line.last() == Some(&b'\r') {
                    line.pop();
                }
                return if line.len() > limit { Err(handles::ERR_HTTP_PROTOCOL) } else { Ok(line) };
            }
            if pending.len() > limit.saturating_add(2) || !self.fill()? {
                return Err(handles::ERR_HTTP_PROTOCOL);
            }
        }
    }

    // @sace-calls pending
    // @sace-calls fill
    /// Appends exactly `n` more bytes to `out`.
    fn take_into(&mut self, mut n: usize, out: &mut Vec<u8>) -> Result<(), i32> {
        while n > 0 {
            if self.pending().is_empty() && !self.fill()? {
                return Err(handles::ERR_HTTP_PROTOCOL);
            }
            let pending = self.pending();
            let k = n.min(pending.len());
            out.extend_from_slice(pending.get(..k).unwrap_or_default());
            self.pos += k;
            n -= k;
        }
        Ok(())
    }

    // @sace-calls pending
    // @sace-calls fill
    /// Appends everything up to end of stream to `out`, failing with `ERR_LIMIT` past `cap`.
    fn take_to_end(&mut self, cap: usize, out: &mut Vec<u8>) -> Result<(), i32> {
        loop {
            let pending = self.pending();
            if out.len().saturating_add(pending.len()) > cap {
                return Err(ERR_LIMIT);
            }
            out.extend_from_slice(pending);
            self.pos = self.buf.len();
            if !self.fill()? {
                return Ok(());
            }
        }
    }
}
