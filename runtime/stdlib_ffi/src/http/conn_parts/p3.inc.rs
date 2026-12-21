impl Read for Conn {
    // @sace-calls conn_arm
    // @sace-calls socket
    // @sace-calls io_mut
    fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
        conn_arm(self.socket(), self.deadline)?;
        self.transport.io_mut().read(buf)
    }
}
impl Write for Conn {
    // @sace-calls conn_arm
    // @sace-calls socket
    // @sace-calls io_mut
    fn write(&mut self, buf: &[u8]) -> io::Result<usize> {
        conn_arm(self.socket(), self.deadline)?;
        self.transport.io_mut().write(buf)
    }

    // @sace-calls conn_arm
    // @sace-calls socket
    // @sace-calls io_mut
    fn flush(&mut self) -> io::Result<()> {
        conn_arm(self.socket(), self.deadline)?;
        self.transport.io_mut().flush()
    }
}
