# A whole line from north to south at $1, with a depot beside it at $2, one train on it, and it leaves
include rail.inc
press "Build railway station"
press "Select railway station orientation" 2nd
drag $1 60 $1 64
drag $1 84 $1 88
press "Autorail"
drag $1 65 $1 83
press "Build train depot"
press "Select railway depot orientation" 1st
click $2 70
close "Concrete"
expect no error
click $2 70
include buy-train.inc
press "Show train's orders" in "Train #1"
click $1 62
click $1 86
expect train 1 orders 2
close "Orders"
press "Current train action" in "Train #1"
expect train 1 moving within 10
