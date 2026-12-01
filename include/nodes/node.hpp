#ifndef GLOVER_NODES_NODE_HPP
#define GLOVER_NODES_NODE_HPP

namespace nodes {

class Node {
public:
    virtual ~Node() = default;
    virtual void run() = 0;
};

} // namespace nodes

#endif // GLOVER_NODES_NODE_HPP
