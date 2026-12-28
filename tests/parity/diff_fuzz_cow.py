"""Flat and nested CoW isolation block builders for differential fuzzing."""
import random
from typing import List, Tuple


def block_list_cow(rng: random.Random, tag: int, extended: bool) -> Tuple[List[str], List[str]]:
    v1, v2, v3 = rng.randint(1, 30), rng.randint(1, 30), rng.randint(1, 30)
    lines = [
        f"  var list{tag}: List<Int> = listNew()\n  listPush(edit list{tag}, {v1})\n  listPush(edit list{tag}, {v2})",
        f"  let snap{tag} = list{tag}\n  listPush(edit list{tag}, {v3})\n  listSet(edit list{tag}, 0, {v3 + 5})",
        f"  accumulator = accumulator + listGet(snap{tag}, 0) + listGet(list{tag}, 0) + listLength(snap{tag}) * 7",
    ]
    if extended:
        lines.extend([
            f"  let popped{tag} = listPop(edit list{tag})\n  match popped{tag}\n    case Some(item)\n      accumulator = accumulator + item",
            f"    case None\n      accumulator = accumulator + 1\n  end\n  listTruncate(edit list{tag}, 1)",
            f"  accumulator = accumulator + listLength(list{tag}) + listLength(snap{tag})",
        ])
    return [], lines


def block_map_bytes_text(rng: random.Random, tag: int, extended: bool) -> Tuple[List[str], List[str]]:
    k1, k2 = rng.randint(1, 9), rng.randint(10, 19)
    lines = [
        f"  var map{tag}: Map<Int, Int> = mapNew()\n  mapSet(edit map{tag}, {k1}, {rng.randint(1, 40)})\n  mapSet(edit map{tag}, {k2}, {rng.randint(1, 40)})",
        f"  var mapCopy{tag} = map{tag}\n  mapSet(edit mapCopy{tag}, {k1}, {rng.randint(50, 99)})\n  let _ = mapRemove(edit mapCopy{tag}, {k2})",
        f"  accumulator = accumulator + mapGet(map{tag}, {k1}) + mapGet(mapCopy{tag}, {k1}) + mapLength(map{tag}) + mapLength(mapCopy{tag})",
        f"  let raw{tag} = bytesFromString(\"sal{tag}\")\n  var rawCopy{tag} = raw{tag}\n  bytesPush(edit rawCopy{tag}, {rng.randint(65, 90)})",
        f"  bytesSet(edit rawCopy{tag}, 0, {rng.randint(48, 57)})",
        f"  accumulator = accumulator + (bytesGet(raw{tag}, 0) as Int) + (bytesGet(rawCopy{tag}, 0) as Int) + bytesLength(rawCopy{tag})",
    ]
    if extended:
        lines.extend([
            f"  var textMap{tag}: Map<String, Int> = mapNew()\n  mapSet(edit textMap{tag}, \"alpha\", {k1})\n  var textMapCopy{tag} = textMap{tag}",
            f"  mapSet(edit textMapCopy{tag}, \"alpha\", {k2})\n  let rendered{tag} = $\"k={{mapGet(textMap{tag}, \"alpha\")}},c={{mapGet(textMapCopy{tag}, \"alpha\")}}\"",
            f"  accumulator = accumulator + stringLength(rendered{tag})",
        ])
    return [], lines


def block_nested_cow(rng: random.Random, tag: int) -> Tuple[List[str], List[str]]:
    k1, v1, v2, v3, bonus = (
        rng.randint(1, 5), rng.randint(5, 25), rng.randint(10, 35), rng.randint(40, 75), rng.randint(50, 90)
    )
    decls = [
        f"record CowBox{tag}\n  items: List<Int>\n  meta: Map<Int, List<Int>>\n  label: String\nend",
        (
            f"function snapCowBox{tag}(edit box: CowBox{tag}, bonus: Int) returns CowBox{tag} effects [alloc]\ndo\n"
            f"  let saved = box\n  listPush(edit box.items, bonus)\n"
            f"  var inner: List<Int> = mapGet(box.meta, {k1})\n  listPush(edit inner, bonus + 1)\n"
            f"  mapSet(edit box.meta, {k1}, inner)\n  return saved\nend"
        ),
    ]
    lines = [
        f"  var seedItems{tag}: List<Int> = listNew()\n  listPush(edit seedItems{tag}, {v1})\n  listPush(edit seedItems{tag}, {v2})",
        f"  var innerList{tag}: List<Int> = listNew()\n  listPush(edit innerList{tag}, {v2})",
        f"  var seedMeta{tag}: Map<Int, List<Int>> = mapNew()\n  mapSet(edit seedMeta{tag}, {k1}, innerList{tag})",
        f"  var box{tag} = CowBox{tag}(items: seedItems{tag}, meta: seedMeta{tag}, label: \"box{tag}\")",
        f"  let before{tag} = box{tag}\n  var copy{tag} = box{tag}",
        f"  listPush(edit copy{tag}.items, {v3})\n  listSet(edit copy{tag}.items, 0, {v3 + 2})",
        f"  let midSnap{tag} = snapCowBox{tag}(edit box{tag}, {bonus})",
        f"  listPush(edit box{tag}.items, {bonus + 7})",
        (
            f"  accumulator = accumulator + listLength(before{tag}.items) * 10 + listGet(before{tag}.items, 0)"
            f" + listLength(midSnap{tag}.items) * 5 + listLength(copy{tag}.items) + listGet(copy{tag}.items, 0)"
            f" + listLength(box{tag}.items) + listLength(mapGet(before{tag}.meta, {k1})) * 3"
            f" + listLength(mapGet(box{tag}.meta, {k1})) + stringLength(before{tag}.label)"
        ),
    ]
    return decls, lines
