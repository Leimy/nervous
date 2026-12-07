# Formatted output

Use `eprint(value)` to inspect a term on stderr while debugging. Use `print(value)` when the term itself is the desired stdout output. Both work without a device argument.

Import `fmt` and compile with `-L lib`. Use `fmt.bytes(template, args)` to build a binary for a message, file, or protocol. Use `fmt.write(dev, template, args)` to write the result to a stdout, file, or other writable I/O device. Supply a newline in the template when the output needs one.

```nv
import fmt;

fn main(output) {
    fmt.write(output, "Part 1: %d\nPart 2: %d\n", [186276, 193050])
}
```

Run this entry with `./nervous -O -L lib -r answers.nv main`. The `-O` flag supplies the stdout device as `output`. Append `>answers.txt` to send the two lines to a file. The CLI prints the return value on stderr. An entry that also reads stdin takes `main(input, output)` and runs with `-I -O`. [Standard input and output](../examples/README.md#standard-input-and-output)

Arguments are consumed left to right. Pass a proper list, using `[]` for zero arguments. Both functions also accept legacy `${value, rest}` pairs terminated by `'end`. For example, `fmt.bytes("%x%%", [255])` returns `${'ok, "ff%"}`.

| Conversion | Argument | Bytes emitted |
|---|---|---|
| `%d` | Signed integer | Decimal digits with a leading minus for negative values |
| `%x` | Signed integer | Lowercase hexadecimal, with a leading minus for negative values |
| `%c` | Integer from 0 to 255 | One raw byte |
| `%s` | Binary | Its exact contents, including embedded zero bytes |
| `%%` | None | One percent sign |

`fmt.bytes` returns `${'ok, binary}` on success. A malformed template or unknown conversion returns `${'error, 'bad_format}`. A wrong argument type or byte value returns `${'error, 'bad_arg}`. A conversion with an exhausted argument chain returns `'missing_arg` in the error tuple, a malformed pair at a conversion returns `'bad_args`, and an unconsumed tail returns `'extra_args`. The table gives the complete conversion syntax.

`fmt.write` builds and validates the whole binary before its first write. The formatted record must fit in memory. It returns `'ok` after `io.iowriteall` completes and propagates formatting and device errors. A device error can occur after a partial write. To produce a stream of records, call it once per record. [I/O library](../lib/io.nv) · [Module source](../lib/fmt.nv)
