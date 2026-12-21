/// A one-shot raw server: reads one request head, writes `reply` verbatim, then closes.
/// Returns the port and the thread (which yields the request bytes).
fn raw_server(reply: &'static [u8]) -> (u16, JoinHandle<Vec<u8>>) {
    let listener = TcpListener::bind("127.0.0.1:0").expect("bind");
    let port = listener.local_addr().expect("addr").port();
    let job = thread::spawn(move || {
        let (mut sock, _) = listener.accept().expect("accept");
        let mut seen = Vec::new();
        let mut buf = [0_u8; 4096];
        while !seen.windows(4).any(|w| w == b"\r\n\r\n") {
            let n = sock.read(&mut buf).expect("read");
            if n == 0 {
                break;
            }
            seen.extend_from_slice(&buf[..n]);
        }
        sock.write_all(reply).expect("write");
        seen
    });
    (port, job)
}
// @sace-calls serial
// @sace-calls open_count
// @sace-calls bind_plain
// @sace-calls start
// @sace-calls accept
// @sace-calls respond
// @sace-calls finish
// @sace-calls close_server
// @sace-calls header
// @sace-calls get
#[test]
fn get_and_post_round_trip_with_custom_headers() {
    let _guard = serial();
    let before = open_count();
    let (srv, port) = bind_plain();
    let mut req = Req::get(format!("http://127.0.0.1:{port}/hello?x=1#frag"));
    req.headers = &[("X-Test", "yes"), ("Accept", "text/plain")];
    let pending = start(&req).expect("starts");
    let (ex, seen) = accept(srv, 5000).expect("accepts");
    assert_eq!((seen.method.as_str(), seen.path.as_str()), ("GET", "/hello?x=1"));
    assert_eq!(seen.header("x-test"), Some("yes"));
    assert_eq!(seen.header("host"), Some(format!("127.0.0.1:{port}").as_str()));
    assert!(!seen.is_tls && seen.group.is_empty());
    assert_eq!(respond(ex, 201, &[("X-Reply", "ok")], b"hi"), ERR_OK);
    let got = finish(pending).expect("response");
    assert_eq!((got.status, got.body.as_slice(), got.header("x-reply")), (201, &b"hi"[..], Some("ok")));
    assert!(!got.is_tls && !got.is_pq && got.group.is_empty() && got.cipher.is_empty());

    let body = vec![b'z'; 200_000];
    let req = Req { method: "POST", body: &body, ..Req::get(format!("http://localhost:{port}/upload")) };
    let pending = start(&req).expect("starts");
    let (ex, seen) = accept(srv, 5000).expect("accepts");
    assert_eq!((seen.method.as_str(), seen.body.len()), ("POST", 200_000));
    assert_eq!(respond(ex, 200, &[], &seen.body[..10]), ERR_OK);
    assert_eq!(finish(pending).expect("response").body, b"zzzzzzzzzz");
    close_server(srv);
    assert_eq!(open_count(), before);
}
// @sace-calls sal_bytes
#[test]
fn head_and_exchange_close_and_consumed_handles() {
    let _guard = serial();
    let before = open_count();
    let (srv, port) = bind_plain();
    let pending = start(&Req { method: "HEAD", ..Req::get(format!("http://127.0.0.1:{port}/")) }).expect("starts");
    let (ex, _) = accept(srv, 5000).expect("accepts");
    assert_eq!(respond(ex, 200, &[], b"body not sent"), ERR_OK);
    let got = finish(pending).expect("response");
    assert_eq!((got.body.len(), got.header("content-length")), (0, Some("13")));
    assert_eq!(sal_std_http_respond(ex, 200, 0, super::sal_bytes(b"")), ERR_INVALID_HANDLE, "respond consumed it");

    let pending = start(&Req::get(format!("http://127.0.0.1:{port}/drop"))).expect("starts");
    let (ex, _) = accept(srv, 5000).expect("accepts");
    assert_eq!(sal_std_http_exchange_close(ex), ERR_OK);
    assert_eq!(finish(pending).map(|m| m.status), Err(handles::ERR_HTTP_PROTOCOL), "no response at all");

    let pending = start(&Req::get(format!("http://127.0.0.1:{port}/bad-status"))).expect("starts");
    let (ex, _) = accept(srv, 5000).expect("accepts");
    assert_eq!(respond(ex, 99, &[], b""), ERR_INVALID_ARG);
    assert_eq!(sal_std_http_exchange_close(ex), ERR_INVALID_HANDLE, "a failed respond still consumes");
    assert!(finish(pending).is_err());
    close_server(srv);
    assert_eq!(open_count(), before);
}
// @sace-calls raw_server
// @sace-calls request
#[test]
fn chunked_close_delimited_and_interim_responses_decode() {
    let _guard = serial();
    let before = open_count();
    let (port, job) = raw_server(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n6;ext=1\r\n world\r\n0\r\nX-Trailer: t\r\n\r\n");
    let got = request(&Req::get(format!("http://127.0.0.1:{port}/chunked"))).expect("chunked");
    assert_eq!(got.body, b"hello world");
    let seen = String::from_utf8(job.join().expect("server")).expect("ascii");
    assert!(seen.starts_with("GET /chunked HTTP/1.1\r\n") && seen.contains("Connection: close\r\n"), "{seen}");

    let (port, job) = raw_server(b"HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\n\r\nuntil close");
    assert_eq!(request(&Req::get(format!("http://127.0.0.1:{port}/"))).expect("eof framed").body, b"until close");
    job.join().expect("server");

    let (port, job) = raw_server(b"HTTP/1.1 200 OK\r\nContent-Length: 3\r\nContent-Length: 4\r\n\r\nabcd");
    assert_eq!(request(&Req::get(format!("http://127.0.0.1:{port}/"))).map(|m| m.status), Err(handles::ERR_HTTP_PROTOCOL));
    job.join().expect("server");

    let (port, job) = raw_server(b"HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nshort");
    assert_eq!(request(&Req::get(format!("http://127.0.0.1:{port}/"))).map(|m| m.status), Err(handles::ERR_HTTP_PROTOCOL), "truncated");
    job.join().expect("server");
    assert_eq!(open_count(), before);
}
