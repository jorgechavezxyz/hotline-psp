# the SDK's linker script with the functions of tools/hot.txt (see tools/pspmodel/order.py) placed first
FNR == NR { hot = hot "    " $1 "(" $2 ")\n"; next }
/\*\(\.text \.stub \.text\.\*/ && !done { printf "%s", hot; done = 1 }
{ print }
