// @sace-calls sal_std_fs_exists
// @sace-calls sal_std_fs_is_file
// @sace-calls sal_std_fs_is_dir
// @sace-calls sal_std_fs_file_size
// @sace-calls sal_std_fs_mkdir_all
// @sace-calls sal_std_fs_remove_file
// @sace-calls sal_std_fs_remove_dir_all
// @sace-calls sal_std_fs_temp_dir
#[test]
fn metadata_mkdir_and_removal() {
    let tmp = common::TempDir::new("meta");
    let deep = tmp.0.join("a").join("b").join("c");
    assert_eq!(sal_std_fs_mkdir_all(sal_p(&deep)), ERR_OK);
    assert_eq!(sal_std_fs_mkdir_all(sal_p(&deep)), ERR_OK, "an existing directory is fine");
    let file = deep.join("f.txt");
    fs::write(&file, b"12345").expect("write");
    assert_eq!((sal_std_fs_exists(sal_p(&file)), sal_std_fs_is_file(sal_p(&file)), sal_std_fs_is_dir(sal_p(&file))), (1, 1, 0));
    assert_eq!((sal_std_fs_exists(sal_p(&deep)), sal_std_fs_is_file(sal_p(&deep)), sal_std_fs_is_dir(sal_p(&deep))), (1, 0, 1));
    assert_eq!(with_out(|out| sal_std_fs_file_size(sal_p(&file), out)), Ok(5));
    assert_eq!(with_out(|out| sal_std_fs_file_size(sal_p(&deep), out)), Err(ERR_INVALID_ARG));
    assert_eq!(sal_std_fs_mkdir_all(sal_p(&file.join("sub"))), ERR_NOT_FOUND, "a file in the way");
    for bad in [-1, 0, sal_str("")] {
        assert_eq!((sal_std_fs_exists(bad), sal_std_fs_is_file(bad), sal_std_fs_is_dir(bad)), (0, 0, 0));
    }
    // `removeDirAll` deletes a link, never what it points at.
    let keep = tmp.0.join("keep");
    fs::create_dir_all(&keep).expect("mkdir keep");
    fs::write(keep.join("precious"), b"!").expect("write");
    symlink(&keep, deep.join("link")).expect("symlink");
    assert_eq!(sal_std_fs_remove_file(sal_p(&file)), ERR_OK);
    assert_eq!(sal_std_fs_remove_file(sal_p(&file)), ERR_NOT_FOUND);
    assert_eq!(sal_std_fs_remove_dir_all(sal_p(&tmp.0.join("a"))), ERR_OK);
    assert_eq!(sal_std_fs_exists(sal_p(&tmp.0.join("a"))), 0);
    assert!(keep.join("precious").is_file(), "the link target survives");
    assert_eq!(sal_std_fs_remove_dir_all(sal_str("/")), ERR_INVALID_ARG, "a root is refused");
    assert_eq!(sal_std_fs_remove_dir_all(sal_p(&tmp.0.join("gone"))), ERR_NOT_FOUND);
    let tmpdir = with_out(|out| sal_std_fs_temp_dir(out)).ok().and_then(read_sal_str);
    assert_eq!(tmpdir.map(PathBuf::from), Some(std::env::temp_dir()));
}
// @sace-calls walk_sorted
// @sace-calls sal_std_fs_walk_open
// @sace-calls sal_std_fs_walk_len
// @sace-calls sal_std_fs_walk_get
// @sace-calls sal_std_fs_walk_close
// @sace-calls sal_std_fs_open_walk_count
#[test]
fn walk_is_sorted_depth_bounded_and_never_follows_links() {
    let tmp = common::TempDir::new("walk");
    let root = tmp.0.join("root");
    for dir in ["b/z", "a", "a.d", "c/d/e"] {
        fs::create_dir_all(root.join(dir)).expect("mkdir");
    }
    for file in ["b/z/2.txt", "b/1.txt", "a/x", "a.txt", "c/d/e/deep"] {
        fs::write(root.join(file), file).expect("write");
    }
    symlink(&root, root.join("b").join("loop")).expect("loop link");
    symlink(tmp.0.join("nowhere"), root.join("dangling")).expect("dangling link");
    let all = walk_sorted(&root, 64).expect("walk");
    let want = ["a", "a.d", "a.txt", "a/x", "b", "b/1.txt", "b/loop", "b/z", "b/z/2.txt", "c", "c/d", "c/d/e", "c/d/e/deep", "dangling"];
    assert_eq!(all, want, "bytewise order, links listed once and never descended");
    assert_eq!(walk_sorted(&root, 1).expect("depth 1"), ["a", "a.d", "a.txt", "b", "c", "dangling"]);
    assert_eq!(walk_sorted(&root, 0).expect("depth 0"), Vec::<String>::new());
    assert_eq!(walk_sorted(&root, 64).expect("again"), all, "deterministic");
    assert_eq!(walk_sorted(&root.join("a.txt"), 4), Err(ERR_INVALID_ARG), "a file is not a walk root");
    assert_eq!(walk_sorted(&root.join("b").join("loop"), 4), Err(ERR_INVALID_ARG), "a linked root is not followed");
    assert_eq!(walk_sorted(&tmp.0.join("missing"), 4), Err(ERR_NOT_FOUND));
    let before = sal_std_fs_open_walk_count();
    let h = with_out(|out| sal_std_fs_walk_open(sal_p(&root), 2, out)).expect("walk_open");
    assert_eq!(sal_std_fs_walk_len(h), 11);
    let first = with_out(|out| sal_std_fs_walk_get(h, 0, out)).ok().and_then(read_sal_str);
    let last = with_out(|out| sal_std_fs_walk_get(h, 10, out)).ok().and_then(read_sal_str);
    assert_eq!((first.as_deref(), last.as_deref()), (Some("a"), Some("dangling")));
    assert_eq!(with_out(|out| sal_std_fs_walk_get(h, 11, out)), Err(ERR_INVALID_ARG));
    assert_eq!(with_out(|out| sal_std_fs_walk_get(h, -1, out)), Err(ERR_INVALID_ARG));
    assert!(sal_std_fs_open_walk_count() > before);
    assert_eq!(sal_std_fs_walk_close(h), ERR_OK);
    assert_eq!(sal_std_fs_walk_close(h), ERR_INVALID_HANDLE, "double close");
    assert_eq!(sal_std_fs_walk_len(h), -1);
    assert_eq!(with_out(|out| sal_std_fs_walk_get(h, 0, out)), Err(ERR_INVALID_HANDLE));
    assert_eq!(with_out(|out| sal_std_fs_walk_open(sal_p(&root), -1, out)), Err(ERR_INVALID_ARG));
    assert_eq!(with_out(|out| sal_std_fs_walk_open(sal_p(&tmp.0.join("missing")), 1, out)), Err(ERR_NOT_FOUND));
}
