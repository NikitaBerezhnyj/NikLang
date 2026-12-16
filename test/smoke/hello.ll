target triple = "x86_64-w64-windows-gnu"

declare void @nl_print_int(i64)

define i32 @main() {
entry:
  call void @nl_print_int(i64 42)
  ret i32 0
}
