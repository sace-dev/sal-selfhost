// @sace-calls read_line_from
#[test]
fn stdin_lines_strip_terminators_and_stop_at_eof() {
    let mut input = Cursor::new(b"first\nsecond\r\n\nno newline".to_vec());
    let mut lines = Vec::new();
    while let Ok(Some(line)) = read_line_from(&mut input) {
        lines.push(line);
    }
    assert_eq!(lines, ["first", "second", "", "no newline"]);
    assert_eq!(read_line_from(&mut input), Ok(None), "EOF stays EOF");
    assert_eq!(read_line_from(&mut Cursor::new(b"\xFF\xFE\n".to_vec())), Err(ERR_INVALID_ARG));
    let mut exact = vec![b'x'; MAX_LINE_BYTES];
    exact.extend_from_slice(b"\r\nnext\n");
    let mut exact = Cursor::new(exact);
    assert_eq!(read_line_from(&mut exact).map(|l| l.map(|s| s.len())), Ok(Some(MAX_LINE_BYTES)));
    assert_eq!(read_line_from(&mut exact), Ok(Some("next".to_string())));
    let long = vec![b'y'; MAX_LINE_BYTES + 1];
    assert_eq!(read_line_from(&mut Cursor::new(long)), Err(ERR_LIMIT));
}
