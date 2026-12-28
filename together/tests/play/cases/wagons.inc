# In the open window of a depot: a locomotive, two wagons of three parts and three plain ones are bought, and put into other orders with the mouse.
press "New Vehicles"
press "Enter one or more keywords" 1st in "Concrete"
type "354.7"
row "354.7 (" in "Concrete"
press "Buy Locomotive"
press "Enter one or more keywords" 2nd in "Concrete"
type "Be ("
row "Be (ČSD" in "Concrete"
press "Buy Wagon"
press "Buy Wagon"
press "Enter one or more keywords" 2nd in "Concrete"
key ctrl+u
type "Glm ("
row "Glm (ČSD" in "Concrete"
press "Buy Wagon"
press "Buy Wagon"
press "Enter one or more keywords" 2nd in "Concrete"
key ctrl+u
type "Np ("
row "Np (ČSD" in "Concrete"
press "Buy Wagon"
close "Concrete"
size 1200 400 in "Train Depot"
count wagons
expect wagons 1 2 3 4 5 6 within 5
# a plain wagon from right behind one of three parts, to the front
pull 4 to 2
expect wagons 1 4 2 3 5 6 within 3
pull 5 to 2
expect wagons 1 4 5 2 3 6 within 3
# in between the two wagons of three parts, and away again
pull 6 to 3
expect wagons 1 4 5 2 6 3 within 3
pull 6 to 4
expect wagons 1 6 4 5 2 3 within 3
# a wagon of three parts, to the end and to the front
pull 2 behind 3
expect wagons 1 6 4 5 3 2 within 3
pull 2 to 6
expect wagons 1 2 6 4 5 3 within 3
look row
# off the train: a wagon of the same kind joins the first one
pull 5 aside
expect wagons 1 2 6 4 3 / 5 within 3
pull 4 aside
expect wagons 1 2 6 3 / 5 4 within 3
# with all that stand behind it
pull 6 ctrl aside
look rows
pull 6 ctrl behind 2
expect wagons 1 2 6 3 / 5 4 within 3
pull 5 ctrl behind 3
expect wagons 1 2 6 3 5 4 within 3
pull 6 to sell
expect wagons 1 2 3 5 4 within 3
pull 3 to sell
expect wagons 1 2 5 4 within 3
expect vehicles 1
expect no error
