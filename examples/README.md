# Parser generation examples

The C# files tracked in this directory train the parse-table profile in `script/generate`. They are verbatim copies
of third-party files:

| File                              | Upstream                                                                                                                                  | Commit                                     | License |
| --------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------ | ------- |
| `JsonWriter.cs`                   | [JamesNK/Newtonsoft.Json](https://github.com/JamesNK/Newtonsoft.Json) `Src/Newtonsoft.Json/JsonWriter.cs`                                 | `52fa3aef1f2cadcd3a3f874251eddc98d3efbbaa` | MIT     |
| `JsonSerializerInternalWriter.cs` | [JamesNK/Newtonsoft.Json](https://github.com/JamesNK/Newtonsoft.Json) `Src/Newtonsoft.Json/Serialization/JsonSerializerInternalWriter.cs` | `52fa3aef1f2cadcd3a3f874251eddc98d3efbbaa` | MIT     |

The directories next to them are checkouts that `script/parse-examples` clones at run time; they are not tracked.

## Newtonsoft.Json license

```text
The MIT License (MIT)

Copyright (c) 2007 James Newton-King

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```
