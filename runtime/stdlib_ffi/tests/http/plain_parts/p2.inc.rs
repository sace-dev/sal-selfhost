#[test]
fn max_body_bytes_caps_every_framing() {
    let _guard = serial();
    let before = open_count();
    let replies: [&'static [u8]; 3] = [
        b"HTTP/1.1 200 OK\r\nContent-Length: 2048\r\n\r\n",
        b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n400\r\n",
        b"HTTP/1.1 200 OK\r\n\r\n0123456789abcdefXYZ",
    ];
    for reply in replies {
        let (port, job) = raw_server(reply);
        let mut req = Req::get(format!("http://127.0.0.1:{port}/big"));
        req.max_body = 16;
        req.timeout_ms = 2000;
        let res = request(&req).map(|m| m.status);
        assert_eq!(res, Err(ERR_LIMIT), "{}", String::from_utf8_lossy(reply));
        job.join().expect("server");
    }
    let (srv, port) = bind_plain();
    let pending = start(&Req { max_body: 4, ..Req::get(format!("http://127.0.0.1:{port}/cap")) }).expect("starts");
    let (ex, _) = accept(srv, 5000).expect("accepts");
    assert_eq!(respond(ex, 200, &[], b"0123456789"), ERR_OK);
    assert_eq!(finish(pending).map(|m| m.status), Err(ERR_LIMIT), "Content-Length over the cap");
    close_server(srv);
    assert_eq!(open_count(), before);
}
#[test]
fn timeouts_and_refused_connections() {
    let _guard = serial();
    let before = open_count();
    let (srv, port) = bind_plain();
    let t0 = Instant::now();
    assert_eq!(accept(srv, 50).map(|(_, m)| m.status), Err(ERR_TIMEOUT));
    assert!(t0.elapsed() < Duration::from_secs(2));
    let mut req = Req::get(format!("http://127.0.0.1:{port}/slow"));
    req.timeout_ms = 200;
    let t0 = Instant::now();
    assert_eq!(request(&req).map(|m| m.status), Err(ERR_TIMEOUT), "nobody answers in time");
    assert!(t0.elapsed() < Duration::from_secs(3));
    close_server(srv);
    assert_eq!(accept(srv, 10).map(|(_, m)| m.status), Err(ERR_INVALID_HANDLE));

    let closed = TcpListener::bind("127.0.0.1:0").expect("bind").local_addr().expect("addr").port();
    assert_eq!(request(&Req::get(format!("http://127.0.0.1:{closed}/"))).map(|m| m.status), Err(handles::ERR_HTTP_CONNECT));
    assert_eq!(open_count(), before);
}
// @sace-calls text
// @sace-calls call
#[test]
fn injection_and_malformed_input_are_rejected() {
    let _guard = serial();
    let before = open_count();
    for url in ["http://127.0.0.1/a\r\nX-Evil: 1", "http://127.0.0.1/a b", "ftp://127.0.0.1/", "http://user:pw@127.0.0.1/", "http://127.0.0.1:0/", "http://127.0.0.1:99999/", "http:///x", "http://[::1/", "http://exämple.com/"] {
        assert_eq!(request(&Req::get(url.to_owned())).map(|m| m.status), Err(handles::ERR_HTTP_INVALID_URL), "{url:?}");
    }
    let list = sal_std_http_headers_new();
    assert_eq!(sal_std_http_headers_push(list, text("X-Ok"), text("a\r\nX-Evil: 1")), ERR_INVALID_ARG);
    assert_eq!(sal_std_http_headers_push(list, text("Bad Name"), text("v")), ERR_INVALID_ARG);
    assert_eq!(sal_std_http_headers_push(list, text(""), text("v")), ERR_INVALID_ARG);
    assert_eq!(sal_std_http_headers_free(list), ERR_OK);
    let mut req = Req::get("http://127.0.0.1:1/".to_owned());
    req.headers = &[("Content-Length", "5")];
    assert_eq!(request(&req).map(|m| m.status), Err(ERR_INVALID_ARG), "framing headers are the library's");
    let req = Req { method: "GET /x HTTP/1.1\r\n", ..Req::get("http://127.0.0.1:1/".to_owned()) };
    assert_eq!(request(&req).map(|m| m.status), Err(ERR_INVALID_ARG));

    let (srv, port) = bind_plain();
    let mut raw = TcpStream::connect(("127.0.0.1", port)).expect("connect");
    raw.write_all(b"GET / HTTP/1.1\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n").expect("write");
    assert_eq!(accept(srv, 5000).map(|(_, m)| m.status), Err(handles::ERR_HTTP_PROTOCOL), "smuggling-shaped request");
    let mut answer = String::new();
    let _ = raw.read_to_string(&mut answer);
    assert!(answer.starts_with("HTTP/1.1 400"), "{answer}");
    close_server(srv);
    assert_eq!(call(|o| super::sal_std_http_server_bind(text("not an address"), o)).0, ERR_INVALID_ARG);
    assert_eq!(open_count(), before);
}
#[test]
fn url_parsing_normalizes_targets_and_host_headers() {
    let url = parse_url("HTTPS://Example.COM?q=1").expect("valid");
    assert_eq!((url.tls, url.host.as_str(), url.port, url.target.as_str(), url.host_header.as_str()), (true, "example.com", 443, "/?q=1", "example.com"));
    let url = parse_url("http://[::1]:8080/p#f").expect("valid");
    assert_eq!((url.host.as_str(), url.port, url.target.as_str(), url.host_header.as_str()), ("::1", 8080, "/p", "[::1]:8080"));
    let url = parse_url("http://127.0.0.1:80").expect("valid");
    assert_eq!((url.target.as_str(), url.host_header.as_str()), ("/", "127.0.0.1"));
}
