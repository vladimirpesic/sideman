#include "transcribe/Weights.h"

#include "TranscriberWeights.h"
#include "common/Json.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace sideman::engine::transcribe
{
namespace
{
static_assert(std::endian::native == std::endian::little, "the weights file holds little-endian float32 tensors");

constexpr std::string_view magic = "SDMNWTS1";
constexpr std::size_t headerBytes = 12;

Error invalid(const std::string& problem)
{
    return makeError("invalid_weights", "The transcriber's weights do not match its architecture: " + problem + ".");
}

struct TensorEntry
{
    std::vector<std::size_t> shape;
    std::size_t offset = 0;
    std::size_t count = 0;
    bool isFloat = false;
};

struct NodeEntry
{
    std::string op;
    std::vector<std::string> inputs;
    std::vector<std::string> outputs;
    std::map<std::string, std::vector<std::int64_t>, std::less<>> attributes; // integer attributes only
};

struct Graph
{
    std::map<std::string, TensorEntry, std::less<>> tensors;
    std::vector<NodeEntry> nodes;
    std::span<const std::byte> data;
};

std::string_view lastPart(std::string_view name)
{
    const auto cut = name.rfind(';');
    return cut == std::string_view::npos ? name : name.substr(cut + 1);
}

std::vector<std::string> strings(json::Value array)
{
    std::vector<std::string> list;
    list.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i)
        list.push_back(array.at(i).asString().value_or(""));
    return list;
}

// An integer or a list of integers; anything else (strings, floats) gives nothing.
std::optional<std::vector<std::int64_t>> integers(json::Value value)
{
    if (const auto single = value.asInt64())
        return std::vector<std::int64_t>{*single};
    if (!value.isArray())
        return std::nullopt;
    std::vector<std::int64_t> list;
    for (std::size_t i = 0; i < value.size(); ++i)
    {
        const auto item = value.at(i).asInt64();
        if (!item)
            return std::nullopt;
        list.push_back(*item);
    }
    return list;
}

std::optional<TensorEntry> tensorEntry(json::Value tensor)
{
    const auto offset = tensor["offset"].asInt64();
    const auto count = tensor["count"].asInt64();
    const auto dims = integers(tensor["shape"]);
    if (!offset || !count || !dims || *offset < 0 || *count < 0)
        return std::nullopt;
    TensorEntry entry{.shape = {},
                      .offset = static_cast<std::size_t>(*offset),
                      .count = static_cast<std::size_t>(*count),
                      .isFloat = tensor["dtype"].asString() == "float32"};
    for (const auto dim : *dims)
    {
        if (dim < 0)
            return std::nullopt;
        entry.shape.push_back(static_cast<std::size_t>(dim));
    }
    return entry;
}

NodeEntry nodeEntry(json::Value node)
{
    NodeEntry entry{.op = node["op"].asString().value_or(""),
                    .inputs = strings(node["inputs"]),
                    .outputs = strings(node["outputs"]),
                    .attributes = {}};
    node["attributes"].forEachMember(
        [&entry](std::string_view key, json::Value value)
        {
            if (auto list = integers(value))
                entry.attributes.emplace(std::string(key), std::move(*list));
        });
    return entry;
}

Result<Graph> readGraph(std::span<const std::byte> file)
{
    if (file.size() < headerBytes || std::memcmp(file.data(), magic.data(), magic.size()) != 0)
        return invalid("the file does not start with " + std::string(magic));
    std::uint32_t indexLength = 0;
    std::memcpy(&indexLength, file.data() + magic.size(), sizeof indexLength);
    if (headerBytes + indexLength > file.size())
        return invalid("the index is longer than the file");
    std::string text(indexLength, '\0');
    std::memcpy(text.data(), file.data() + headerBytes, indexLength);
    auto document = json::Document::parse(text);
    if (!document.ok())
        return invalid("the index is not JSON");
    const auto root = document.value().root();
    Graph graph;
    graph.data = file.subspan(headerBytes + indexLength);
    const auto tensors = root["tensors"];
    for (std::size_t i = 0; i < tensors.size(); ++i)
    {
        auto entry = tensorEntry(tensors.at(i));
        const auto name = tensors.at(i)["name"].asString();
        if (!entry || !name)
            return invalid("tensor " + std::to_string(i) + " is incomplete");
        const std::size_t width = entry->isFloat ? sizeof(float) : sizeof(std::int64_t);
        if (entry->offset > graph.data.size() || entry->count > (graph.data.size() - entry->offset) / width)
            return invalid("tensor " + *name + " lies outside the file");
        graph.tensors.emplace(*name, std::move(*entry));
    }
    const auto nodes = root["nodes"];
    for (std::size_t i = 0; i < nodes.size(); ++i)
        graph.nodes.push_back(nodeEntry(nodes.at(i)));
    return graph;
}

std::string shapeText(const std::vector<std::size_t>& shape)
{
    std::string text = "[";
    for (std::size_t i = 0; i < shape.size(); ++i)
        text += (i == 0 ? "" : ", ") + std::to_string(shape[i]);
    return text + "]";
}

// Reads parameters through the graph; the first problem is kept and every later read gives empty values.
class Reader
{
public:
    explicit Reader(const Graph& g)
        : graph(&g)
    {
    }

    std::vector<float> floats(std::string_view nodeOutput, std::string_view op, std::size_t input,
                              const std::vector<std::size_t>& shape)
    {
        const NodeEntry* node = find(nodeOutput, op);
        if (node == nullptr)
            return {};
        if (input >= node->inputs.size())
        {
            fail(std::string(nodeOutput) + " has no input " + std::to_string(input));
            return {};
        }
        const auto tensor = graph->tensors.find(node->inputs[input]);
        if (tensor == graph->tensors.end() || !tensor->second.isFloat)
        {
            fail(std::string(nodeOutput) + " input " + std::to_string(input) + " is not a float tensor");
            return {};
        }
        if (tensor->second.shape != shape)
        {
            fail(std::string(nodeOutput) + " input " + std::to_string(input) + " has the shape "
                 + shapeText(tensor->second.shape) + ", not " + shapeText(shape));
            return {};
        }
        std::vector<float> values(tensor->second.count);
        if (!values.empty())
            std::memcpy(values.data(), graph->data.data() + tensor->second.offset, values.size() * sizeof(float));
        return values;
    }

    float scalar(std::string_view nodeOutput, std::string_view op, std::size_t input,
                 const std::vector<std::size_t>& shape)
    {
        const auto values = floats(nodeOutput, op, input, shape);
        return values.size() == 1 ? values.front() : 0.0f;
    }

    struct ConvolutionShape
    {
        std::size_t outputs = 0;
        std::size_t inputs = 0;
        std::size_t height = 0;
        std::size_t width = 0;
        std::size_t stride = 1;
        std::array<std::int64_t, 4> pads{}; // top, left, bottom, right
    };

    Convolution convolution(std::string_view nodeOutput, const ConvolutionShape& shape)
    {
        Convolution conv{.outputs = shape.outputs,
                         .inputs = shape.inputs,
                         .height = shape.height,
                         .width = shape.width,
                         .stride = shape.stride,
                         .padTop = static_cast<std::size_t>(shape.pads[0]),
                         .padLeft = static_cast<std::size_t>(shape.pads[1]),
                         .weights =
                             floats(nodeOutput, "Conv", 1, {shape.outputs, shape.inputs, shape.height, shape.width}),
                         .bias = floats(nodeOutput, "Conv", 2, {shape.outputs})};
        const NodeEntry* node = find(nodeOutput, "Conv");
        if (node == nullptr)
            return conv;
        const auto h = static_cast<std::int64_t>(shape.height);
        const auto w = static_cast<std::int64_t>(shape.width);
        const auto s = static_cast<std::int64_t>(shape.stride);
        expectAttribute(*node, nodeOutput, "kernel_shape", {h, w});
        expectAttribute(*node, nodeOutput, "strides", {1, s});
        expectAttribute(*node, nodeOutput, "dilations", {1, 1});
        expectAttribute(*node, nodeOutput, "group", {1});
        expectAttribute(*node, nodeOutput, "pads", {shape.pads.begin(), shape.pads.end()});
        return conv;
    }

    void expectAttribute(std::string_view nodeOutput, std::string_view op, std::string_view name,
                         const std::vector<std::int64_t>& expected)
    {
        if (const NodeEntry* node = find(nodeOutput, op))
            expectAttribute(*node, nodeOutput, name, expected);
    }

    [[nodiscard]] const std::optional<Error>& failure() const noexcept { return problem; }

private:
    const NodeEntry* find(std::string_view nodeOutput, std::string_view op)
    {
        const NodeEntry* found = nullptr;
        int matches = 0;
        for (const auto& node : graph->nodes)
        {
            if (std::ranges::any_of(node.outputs,
                                    [nodeOutput](const std::string& o) { return lastPart(o) == nodeOutput; }))
            {
                found = &node;
                ++matches;
            }
        }
        if (matches != 1)
        {
            fail("the graph has " + std::to_string(matches) + " nodes named " + std::string(nodeOutput));
            return nullptr;
        }
        if (found->op != op)
        {
            fail(std::string(nodeOutput) + " is a " + found->op + " node, not " + std::string(op));
            return nullptr;
        }
        return found;
    }

    void expectAttribute(const NodeEntry& node, std::string_view nodeOutput, std::string_view name,
                         const std::vector<std::int64_t>& expected)
    {
        const auto attribute = node.attributes.find(name);
        if (attribute == node.attributes.end() || attribute->second != expected)
            fail(std::string(nodeOutput) + " has another " + std::string(name));
    }

    void fail(const std::string& text)
    {
        if (!problem)
            problem = invalid(text);
    }

    const Graph* graph;
    std::optional<Error> problem;
};

constexpr std::size_t contourChannels = 8;
constexpr std::size_t featureChannels = 32;

void readFrontEnd(Reader& reader, ModelWeights& weights)
{
    const std::vector<std::size_t> kernels{binsPerOctave, 1, 1, cqtKernelLength};
    const auto kernelStride = static_cast<std::int64_t>(cqtKernelLength);
    weights.cqtReal = reader.floats("model_1/cq_t2010v2_1/conv1d", "Conv", 1, kernels);
    weights.cqtRealBias = reader.floats("model_1/cq_t2010v2_1/conv1d", "Conv", 2, {binsPerOctave});
    reader.expectAttribute("model_1/cq_t2010v2_1/conv1d", "Conv", "strides", {1, kernelStride});
    weights.cqtImaginary = reader.floats("model_1/cq_t2010v2_1/conv1d_1", "Conv", 1, kernels);
    weights.cqtImaginaryBias = reader.floats("model_1/cq_t2010v2_1/conv1d_1", "Conv", 2, {binsPerOctave});
    reader.expectAttribute("model_1/cq_t2010v2_1/conv1d_1", "Conv", "strides", {1, kernelStride});
    weights.lowpass = reader.floats("model_1/cq_t2010v2_1/conv1d_2", "Conv", 1, {1, 1, 1, cqtKernelLength});
    weights.lowpassBias = reader.scalar("model_1/cq_t2010v2_1/conv1d_2", "Conv", 2, {1});
    reader.expectAttribute("model_1/cq_t2010v2_1/conv1d_2", "Conv", "strides", {1, 2});
    weights.binScale = reader.floats("model_1/cq_t2010v2_1/mul_1", "Mul", 1, {cqtBins, 1, 1});
    weights.logEpsilon = reader.scalar("model_1/normalized_log_1/add", "Add", 1, {});
    weights.logToBase10 = reader.scalar("model_1/normalized_log_1/Log_11", "Mul", 1, {});
    weights.logFactor = reader.scalar("model_1/normalized_log_1/mul", "Mul", 1, {});
    weights.normScale = reader.scalar("model_1/batch_normalization/FusedBatchNormV32", "Mul", 1, {1});
    weights.normOffset = reader.scalar("model_1/batch_normalization/FusedBatchNormV33", "Add", 1, {1});
}

void readNetwork(Reader& reader, ModelWeights& weights)
{
    weights.contour = reader.convolution("model_1/conv2d_1/Conv2D1", {.outputs = contourChannels,
                                                                      .inputs = contourChannels,
                                                                      .height = 3,
                                                                      .width = 39,
                                                                      .stride = 1,
                                                                      .pads = {1, 19, 1, 19}});
    weights.contourReduced = reader.convolution(
        "model_1/contours-reduced/BiasAdd/ReadVariableOp",
        {.outputs = 1, .inputs = contourChannels, .height = 5, .width = 5, .stride = 1, .pads = {2, 2, 2, 2}});
    weights.note = reader.convolution(
        "model_1/conv2d_2/BiasAdd/ReadVariableOp",
        {.outputs = featureChannels, .inputs = 1, .height = 7, .width = 7, .stride = 3, .pads = {3, 2, 3, 2}});
    weights.noteReduced = reader.convolution(
        "model_1/conv2d_3/BiasAdd/ReadVariableOp",
        {.outputs = 1, .inputs = featureChannels, .height = 7, .width = 3, .stride = 1, .pads = {3, 1, 3, 1}});
    weights.onset = reader.convolution("model_1/conv2d_4/Conv2D1", {.outputs = featureChannels,
                                                                    .inputs = contourChannels,
                                                                    .height = 5,
                                                                    .width = 5,
                                                                    .stride = 3,
                                                                    .pads = {2, 1, 2, 1}});
    weights.onsetReduced = reader.convolution(
        "model_1/conv2d_5/BiasAdd/ReadVariableOp",
        {.outputs = 1, .inputs = featureChannels + 1, .height = 3, .width = 3, .stride = 1, .pads = {1, 1, 1, 1}});
}
} // namespace

Result<ModelWeights> parseWeights(std::span<const std::byte> file)
{
    auto graph = readGraph(file);
    if (!graph.ok())
        return graph.error();
    Reader reader(graph.value());
    ModelWeights weights;
    readFrontEnd(reader, weights);
    readNetwork(reader, weights);
    if (reader.failure())
        return *reader.failure();
    return weights;
}

const Result<ModelWeights>& builtInWeights()
{
    static const Result<ModelWeights> weights = parseWeights(
        std::as_bytes(std::span<const char>(TranscriberWeights::basic_pitch_weights,
                                            static_cast<std::size_t>(TranscriberWeights::basic_pitch_weightsSize))));
    return weights;
}
} // namespace sideman::engine::transcribe
